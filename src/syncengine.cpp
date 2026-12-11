#include "syncengine.h"

#include "crmclient.h"
#include "database.h"

#include <QDebug>
#include <QHash>
#include <QSet>
#include <QUuid>

namespace {

QString nowIso()
{
    return toIsoDateTime(QDateTime::currentDateTimeUtc());
}

bool tagMatches(const SyncConfig &config, const QString &name)
{
    if (!config.projectTagNames.isEmpty())
        return config.projectTagNames.contains(name);
    if (config.projectTagPrefix.isEmpty())
        return false;
    return name.startsWith(config.projectTagPrefix);
}

QSet<qint64> projectIdsFor(const QVector<UserRow> &users,
                           const QSet<qint64> &customIds,
                           const SyncConfig &config)
{
    QSet<qint64> ids;
    for (const UserRow &user : users) {
        for (const UserTag &tag : user.tags) {
            if (customIds.contains(tag.id) || tagMatches(config, tag.name)) {
                ids.insert(user.id);
                break;
            }
        }
    }
    return ids;
}

QVector<SnapshotRow> buildBackfill(Database &db, const SyncConfig &config, const QDateTime &now)
{
    QVector<SnapshotRow> rows;

    QDate start = parseIsoDate(config.projectStartDate);
    if (!start.isValid())
        start = QDate(2025, 2, 1);
    const QDate end = QDate::currentDate().addDays(-1);
    if (!start.isValid() || start > end)
        return rows;

    const QVector<QDate> projectDates = db.projectCreatedDates();
    const QVector<QDate> allDates = db.allUserCreatedDates();
    const QVector<QDate> managerDates = db.managerCreatedDates();

    auto daily = [start, end](const QVector<QDate> &dates) {
        QHash<QDate, int> perDay;
        int baseline = 0;
        for (const QDate &day : dates) {
            if (!day.isValid())
                continue;
            if (day < start)
                ++baseline;
            else if (day <= end)
                perDay[day] += 1;
        }
        return qMakePair(baseline, perDay);
    };

    const auto project = daily(projectDates);
    const auto all = daily(allDates);
    const auto managers = daily(managerDates);

    int projectCurrent = project.first;
    int allCurrent = all.first;
    int managersCurrent = managers.first;

    for (QDate cursor = start; cursor <= end; cursor = cursor.addDays(1)) {
        projectCurrent += project.second.value(cursor, 0);
        allCurrent += all.second.value(cursor, 0);
        managersCurrent += managers.second.value(cursor, 0);

        SnapshotRow row;
        row.date = cursor;
        row.takenAt = now;
        row.projectUsers = projectCurrent;
        row.totalUsers = allCurrent;
        row.volunteers = managersCurrent;
        row.source = QStringLiteral("backfill");
        rows.append(row);
    }
    return rows;
}

}

SyncResult SyncEngine::run(const SyncConfig &config, bool forceFull, const ProgressFn &progress)
{
    SyncResult result;
    result.mode = forceFull ? QStringLiteral("full") : QStringLiteral("incremental");

    auto report = [&progress](const QString &message, int percent) {
        if (progress)
            progress(message, percent);
    };

    if (config.apiKey.trimmed().isEmpty()) {
        result.error = QStringLiteral("API-ключ не задан. Укажите его в настройках.");
        return result;
    }

    Database db(QStringLiteral("sync_")
                + QUuid::createUuid().toString(QUuid::WithoutBraces));
    QString dbError;
    if (!db.open(config.databasePath, &dbError)) {
        result.error = QStringLiteral("Не удалось открыть локальную базу: %1").arg(dbError);
        return result;
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    db.setMeta(QStringLiteral("last_attempt_at"), toIsoDateTime(now));

    auto fail = [&db, &result](const QString &message) -> SyncResult {
        db.setMeta(QStringLiteral("last_error"), message);
        result.ok = false;
        result.error = message;
        qWarning().noquote() << "Sync failed:" << message;
        return result;
    };

    report(QStringLiteral("Подключение к CRM…"), 2);

    CrmClient client(config);
    QString error;
    if (!client.authenticate(&error))
        return fail(error);

    report(QStringLiteral("Авторизация выполнена…"), 5);

    const int knownUsers = db.countUsers();
    const QDateTime lastFull = parseIsoDateTime(db.meta(QStringLiteral("last_full_sync_at")));
    bool full = forceFull;
    if (!full) {
        if (knownUsers == 0 || !lastFull.isValid())
            full = true;
        else if (lastFull.secsTo(now) >= config.fullSyncIntervalSeconds)
            full = true;
    }

    auto runFull = [&]() -> bool {
        report(QStringLiteral("Загрузка пользователей из CRM…"), 8);
        QVector<UserRow> users;
        QString fetchError;
        if (!client.fetchUsers({}, &users, &fetchError,
                               [&report](const QString &message, int percent) {
                                   report(message, 8 + (percent > 0 ? percent * 47 / 100 : 8));
                               })) {
            error = QStringLiteral("Не удалось загрузить пользователей: %1").arg(fetchError);
            return false;
        }

        report(QStringLiteral("Загрузка волонтёров…"), 58);
        QVector<ManagerRow> managers;
        if (!client.fetchManagers(&managers, &fetchError,
                                  [&report](const QString &message, int percent) {
                                      report(message, 58 + (percent > 0 ? percent * 10 / 100 : 4));
                                  })) {
            error = QStringLiteral("Не удалось загрузить волонтёров: %1").arg(fetchError);
            return false;
        }

        report(QStringLiteral("Сохранение пользователей…"), 70);
        const QSet<qint64> customIds = db.customTagIds();
        const QSet<qint64> projectIds = projectIdsFor(users, customIds, config);
        if (!db.replaceUsers(users, projectIds)) {
            error = QStringLiteral("Не удалось сохранить пользователей: %1").arg(db.lastError());
            return false;
        }
        if (!db.replaceManagers(managers)) {
            error = QStringLiteral("Не удалось сохранить волонтёров: %1").arg(db.lastError());
            return false;
        }

        report(QStringLiteral("Обновление справочников…"), 78);
        struct ReferenceTask
        {
            const char *path;
            const char *table;
        };
        const ReferenceTask tasks[] = {
            {"/clientStatuses", "client_statuses"},
            {"/advSources", "adv_sources"},
            {"/createSources", "create_sources"},
            {"/filials", "filials"},
        };
        for (const ReferenceTask &task : tasks) {
            QVector<ReferenceRow> rows;
            QString referenceError;
            if (!client.fetchReference(QString::fromLatin1(task.path), &rows, &referenceError)) {
                qWarning().noquote() << "Не удалось обновить справочник"
                                     << task.table << ":" << referenceError;
                continue;
            }
            db.replaceReference(QString::fromLatin1(task.table), rows);
        }
        db.setMeta(QStringLiteral("user_details_version"), QStringLiteral("1"));

        result.loadedUsers = users.size();
        result.loadedManagers = managers.size();

        const QString finished = nowIso();
        db.setMeta(QStringLiteral("last_full_sync_at"), finished);
        db.setMeta(QStringLiteral("last_incremental_at"), finished);
        return true;
    };

    auto runIncremental = [&]() -> bool {
        QDateTime lastSync = parseIsoDateTime(
            db.meta(QStringLiteral("last_incremental_at"),
                    db.meta(QStringLiteral("last_success_at"))));
        if (!lastSync.isValid())
            return false;

        QDateTime since = lastSync.addSecs(-config.incrementalOverlapSeconds);
        if (since > now)
            since = now.addSecs(-config.incrementalOverlapSeconds);

        report(QStringLiteral("Инкрементальная загрузка пользователей…"), 12);
        QVector<UserRow> users;
        QString fetchError;
        if (!client.fetchUsers(since, &users, &fetchError,
                               [&report](const QString &message, int percent) {
                                   report(message, 12 + (percent > 0 ? percent * 50 / 100 : 8));
                               })) {
            error = QStringLiteral("Инкрементальная загрузка не удалась: %1").arg(fetchError);
            return false;
        }

        report(QStringLiteral("Загрузка волонтёров…"), 66);
        QVector<ManagerRow> managers;
        if (!client.fetchManagers(&managers, &fetchError)) {
            error = QStringLiteral("Не удалось загрузить волонтёров: %1").arg(fetchError);
            return false;
        }

        if (!users.isEmpty()) {
            const QSet<qint64> customIds = db.customTagIds();
            const QSet<qint64> projectIds = projectIdsFor(users, customIds, config);
            report(QStringLiteral("Сохранение изменений…"), 82);
            if (!db.upsertUsers(users, projectIds)) {
                error = QStringLiteral("Не удалось сохранить изменения: %1").arg(db.lastError());
                return false;
            }
        }
        if (!db.replaceManagers(managers)) {
            error = QStringLiteral("Не удалось сохранить волонтёров: %1").arg(db.lastError());
            return false;
        }

        result.loadedUsers = users.size();
        result.loadedManagers = managers.size();
        db.setMeta(QStringLiteral("last_incremental_at"), nowIso());
        return true;
    };

    bool success = false;
    if (!full) {
        success = runIncremental();
        if (!success) {
            qWarning().noquote() << "Инкрементальная синхронизация не удалась, выполняю полную:"
                                 << error;
            full = true;
            error.clear();
        }
    }
    if (!success)
        success = runFull();
    if (!success)
        return fail(error.isEmpty() ? QStringLiteral("Синхронизация не удалась.") : error);

    report(QStringLiteral("Подготовка истории…"), 90);
    if (!db.minSnapshotDate().isValid()) {
        const QVector<SnapshotRow> rows = buildBackfill(db, config, now);
        if (!rows.isEmpty() && !db.insertSnapshots(rows))
            qWarning().noquote() << "Не удалось сохранить оценочную историю:" << db.lastError();
        qInfo().noquote() << "Оценочная история:" << rows.size() << "дней";
    }

    const int projectUsers = db.countProjectUsers();
    const int totalUsers = db.countUsers();
    const int volunteers = db.countManagers();

    SnapshotRow snapshot;
    snapshot.date = QDate::currentDate();
    snapshot.takenAt = QDateTime::currentDateTimeUtc();
    snapshot.projectUsers = projectUsers;
    snapshot.totalUsers = totalUsers;
    snapshot.volunteers = volunteers;
    snapshot.source = QStringLiteral("live");
    if (!db.upsertSnapshot(snapshot))
        qWarning().noquote() << "Не удалось сохранить снапшот:" << db.lastError();

    const QString finished = nowIso();
    db.setMeta(QStringLiteral("last_success_at"), finished);
    db.setMeta(QStringLiteral("last_error"), QString());
    db.setMeta(QStringLiteral("last_sync_mode"), full ? QStringLiteral("full")
                                                      : QStringLiteral("incremental"));

    result.ok = true;
    result.mode = full ? QStringLiteral("full") : QStringLiteral("incremental");
    result.projectUsers = projectUsers;
    result.totalUsers = totalUsers;
    result.volunteers = volunteers;
    result.finishedAt = finished;

    report(QStringLiteral("Готово"), 100);
    qInfo().noquote() << "Синхронизация завершена:" << result.mode
                      << "участников" << projectUsers << "пользователей" << totalUsers
                      << "волонтёров" << volunteers;
    return result;
}
