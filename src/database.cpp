#include "database.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

namespace {

const QStringList kSchema = {
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS users ("
        " id INTEGER PRIMARY KEY,"
        " created_at TEXT,"
        " updated_at TEXT,"
        " is_project INTEGER NOT NULL DEFAULT 0,"
        " fetched_at TEXT NOT NULL,"
        " name TEXT,"
        " city TEXT,"
        " birthday TEXT,"
        " sex TEXT,"
        " client_state_id INTEGER,"
        " adv_source_id INTEGER,"
        " create_source_id INTEGER,"
        " phone TEXT,"
        " email TEXT"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS tags ("
        " id INTEGER PRIMARY KEY,"
        " name TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS custom_tags ("
        " tag_id INTEGER PRIMARY KEY,"
        " added_at TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS user_tags ("
        " user_id INTEGER NOT NULL,"
        " tag_id INTEGER NOT NULL,"
        " PRIMARY KEY (user_id, tag_id)"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS user_managers ("
        " user_id INTEGER NOT NULL,"
        " manager_id INTEGER NOT NULL,"
        " PRIMARY KEY (user_id, manager_id)"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS managers ("
        " id INTEGER PRIMARY KEY,"
        " created_at TEXT,"
        " fetched_at TEXT NOT NULL,"
        " name TEXT"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS snapshots ("
        " snapshot_date TEXT PRIMARY KEY,"
        " taken_at TEXT NOT NULL,"
        " project_users INTEGER NOT NULL,"
        " total_users INTEGER NOT NULL,"
        " volunteers INTEGER NOT NULL,"
        " source TEXT NOT NULL DEFAULT 'live'"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS meta ("
        " key TEXT PRIMARY KEY,"
        " value TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS participant_notes ("
        " id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " user_id INTEGER NOT NULL,"
        " author TEXT NOT NULL,"
        " body TEXT NOT NULL,"
        " created_at TEXT NOT NULL,"
        " updated_at TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE INDEX IF NOT EXISTS idx_participant_notes_user ON participant_notes(user_id)"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS local_user_tags ("
        " user_id INTEGER NOT NULL,"
        " tag_id INTEGER NOT NULL,"
        " added_at TEXT NOT NULL,"
        " PRIMARY KEY (user_id, tag_id)"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS participant_work ("
        " user_id INTEGER PRIMARY KEY,"
        " in_work INTEGER NOT NULL DEFAULT 0,"
        " updated_at TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS client_statuses ("
        " id INTEGER PRIMARY KEY,"
        " name TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS adv_sources ("
        " id INTEGER PRIMARY KEY,"
        " name TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS create_sources ("
        " id INTEGER PRIMARY KEY,"
        " name TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS filials ("
        " id INTEGER PRIMARY KEY,"
        " name TEXT NOT NULL"
        ")"),
    QStringLiteral(
        "CREATE TABLE IF NOT EXISTS user_details ("
        " user_id INTEGER PRIMARY KEY,"
        " attributes_json TEXT NOT NULL DEFAULT '[]',"
        " filials_json TEXT NOT NULL DEFAULT '[]',"
        " links_json TEXT NOT NULL DEFAULT '{}'"
        ")"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS idx_user_tags_tag ON user_tags(tag_id)"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS idx_user_managers_manager ON user_managers(manager_id)"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS idx_users_project ON users(is_project)"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS idx_users_created ON users(created_at)"),
};

QString nowIso()
{
    return toIsoDateTime(QDateTime::currentDateTimeUtc());
}

QString userAttributesJson(const UserRow &user)
{
    return QString::fromUtf8(
        QJsonDocument(QJsonArray::fromVariantList(user.attributes)).toJson(QJsonDocument::Compact));
}

QString userFilialsJson(const UserRow &user)
{
    QJsonArray filials;
    for (qint64 id : user.filialIds)
        filials.append(id);
    return QString::fromUtf8(QJsonDocument(filials).toJson(QJsonDocument::Compact));
}

QString userLinksJson(const UserRow &user)
{
    return QString::fromUtf8(
        QJsonDocument(QJsonObject::fromVariantMap(user.links)).toJson(QJsonDocument::Compact));
}

QVariant dateOrNull(const QDateTime &value)
{
    return value.isValid() ? QVariant(toIsoDateTime(value)) : QVariant();
}

bool isReferenceTable(const QString &table)
{
    return table == QLatin1String("client_statuses")
        || table == QLatin1String("adv_sources")
        || table == QLatin1String("create_sources")
        || table == QLatin1String("filials")
        || table == QLatin1String("managers");
}

}

Database::Database(QString connectionName)
    : connectionName_(std::move(connectionName))
{
}

Database::~Database()
{
    close();
}

void Database::setError(const QString &error) const
{
    lastError_ = error;
    qWarning().noquote() << "Database:" << error;
}

QString Database::lastError() const
{
    return lastError_;
}

bool Database::open(const QString &path, QString *error)
{
    close();
    lastError_.clear();

    if (path.trimmed().isEmpty()) {
        setError(QStringLiteral("Не задан путь к локальной базе данных."));
        if (error)
            *error = lastError_;
        return false;
    }

    if (path != QLatin1String(":memory:")) {
        const QFileInfo info(path);
        QDir().mkpath(info.absolutePath());
    }

    db_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
    db_.setDatabaseName(path);
    db_.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=30000"));
    if (!db_.open()) {
        setError(QStringLiteral("Не удалось открыть базу %1: %2").arg(path, db_.lastError().text()));
        if (error)
            *error = lastError_;
        close();
        return false;
    }

    QSqlQuery pragma(db_);
    pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    pragma.exec(QStringLiteral("PRAGMA busy_timeout=30000"));
    pragma.exec(QStringLiteral("PRAGMA foreign_keys=ON"));

    if (!initSchema(error)) {
        close();
        return false;
    }

    if (path != QLatin1String(":memory:")) {
#ifdef Q_OS_UNIX
        const QFileInfo info(path);
        const QString directory = info.absolutePath();
        const QString appDataDirectory =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

        // A custom database path may live in a shared directory, so only the
        // application's own data directory is chmod'ed.
        if (!appDataDirectory.isEmpty()
            && QDir::cleanPath(directory) == QDir::cleanPath(appDataDirectory)) {
            QFile::setPermissions(directory, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                               | QFileDevice::ExeOwner);
            QDir parent(directory);
            if (parent.cdUp())
                QFile::setPermissions(parent.absolutePath(),
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                          | QFileDevice::ExeOwner);
        }

        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        for (const QString &suffix : {QStringLiteral("-wal"), QStringLiteral("-shm")}) {
            const QString sidecar = path + suffix;
            if (QFile::exists(sidecar))
                QFile::setPermissions(sidecar,
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        }
#endif
    }

    path_ = path;
    return true;
}

void Database::close()
{
    if (db_.isValid()) {
        if (db_.isOpen())
            db_.close();
        db_ = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName_);
    }
    path_.clear();
}

bool Database::isOpen() const
{
    return db_.isValid() && db_.isOpen();
}

QString Database::path() const
{
    return path_;
}

bool Database::execSimple(const QString &sql)
{
    QSqlQuery query(db_);
    if (!query.exec(sql)) {
        setError(QStringLiteral("SQL error: %1 (%2)").arg(query.lastError().text(), sql.left(120)));
        return false;
    }
    return true;
}

bool Database::initSchema(QString *error)
{
    for (const QString &statement : kSchema) {
        if (!execSimple(statement)) {
            if (error)
                *error = lastError_;
            return false;
        }
    }

    // Existing installations predate the manager name column.
    QSqlQuery migrate(db_);
    migrate.exec(QStringLiteral("ALTER TABLE managers ADD COLUMN name TEXT"));
    return true;
}

QString Database::meta(const QString &key, const QString &fallback) const
{
    if (!isOpen())
        return fallback;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("SELECT value FROM meta WHERE key = ?"));
    query.addBindValue(key);
    if (!query.exec() || !query.next())
        return fallback;
    return query.value(0).toString();
}

void Database::setMeta(const QString &key, const QString &value)
{
    if (!isOpen())
        return;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT INTO meta(key, value) VALUES (?, ?) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value"));
    query.addBindValue(key);
    query.addBindValue(value.isNull() ? QStringLiteral("") : value);
    if (!query.exec())
        setError(QStringLiteral("Не удалось сохранить meta %1: %2").arg(key, query.lastError().text()));
}

int Database::countUsers() const
{
    if (!isOpen())
        return 0;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM users")) || !query.next())
        return 0;
    return query.value(0).toInt();
}

int Database::countProjectUsers() const
{
    if (!isOpen())
        return 0;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM users WHERE is_project = 1")) || !query.next())
        return 0;
    return query.value(0).toInt();
}

int Database::countManagers() const
{
    if (!isOpen())
        return 0;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM managers")) || !query.next())
        return 0;
    return query.value(0).toInt();
}

int Database::countUsersForTags(const QVector<qint64> &tagIds) const
{
    if (!isOpen() || tagIds.isEmpty())
        return 0;

    QStringList ids;
    ids.reserve(tagIds.size());
    for (qint64 id : tagIds)
        ids.append(QString::number(id));

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT COUNT(DISTINCT user_id) FROM user_tags WHERE tag_id IN (%1)")
                            .arg(ids.join(QLatin1Char(',')));
    if (!query.exec(sql) || !query.next())
        return 0;
    return query.value(0).toInt();
}

QSet<qint64> Database::managerIdsForTags(const QVector<qint64> &tagIds) const
{
    QSet<qint64> result;
    if (!isOpen() || tagIds.isEmpty())
        return result;

    QStringList ids;
    ids.reserve(tagIds.size());
    for (qint64 id : tagIds)
        ids.append(QString::number(id));

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT DISTINCT um.manager_id FROM user_managers um "
        "JOIN user_tags ut ON ut.user_id = um.user_id "
        "JOIN managers m ON m.id = um.manager_id "
        "WHERE ut.tag_id IN (%1)")
                            .arg(ids.join(QLatin1Char(',')));
    if (!query.exec(sql))
        return result;
    while (query.next())
        result.insert(query.value(0).toLongLong());
    return result;
}

QVector<TagRow> Database::tagsWithCounts() const
{
    QVector<TagRow> result;
    if (!isOpen())
        return result;

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT t.id, t.name, COUNT(DISTINCT ut.user_id) AS users, "
        "EXISTS(SELECT 1 FROM custom_tags c WHERE c.tag_id = t.id) AS is_custom "
        "FROM tags t LEFT JOIN user_tags ut ON ut.tag_id = t.id "
        "GROUP BY t.id, t.name ORDER BY t.name");
    if (!query.exec(sql))
        return result;

    while (query.next()) {
        TagRow row;
        row.id = query.value(0).toLongLong();
        row.name = query.value(1).toString();
        row.users = query.value(2).toInt();
        row.custom = query.value(3).toInt() != 0;
        result.append(row);
    }
    return result;
}

QSet<qint64> Database::customTagIds() const
{
    QSet<qint64> result;
    if (!isOpen())
        return result;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT tag_id FROM custom_tags")))
        return result;
    while (query.next())
        result.insert(query.value(0).toLongLong());
    return result;
}

bool Database::addCustomTag(qint64 tagId)
{
    if (!isOpen())
        return false;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO custom_tags(tag_id, added_at) VALUES (?, ?)"));
    query.addBindValue(tagId);
    query.addBindValue(nowIso());
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }
    return true;
}

bool Database::removeCustomTag(qint64 tagId)
{
    if (!isOpen())
        return false;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("DELETE FROM custom_tags WHERE tag_id = ?"));
    query.addBindValue(tagId);
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }
    return true;
}

bool Database::replaceUsers(const QVector<UserRow> &users, const QSet<qint64> &projectIds)
{
    if (!isOpen())
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    bool ok = true;
    const QString fetchedAt = nowIso();

    auto rollback = [this, &ok]() {
        ok = false;
        db_.rollback();
    };

    {
        QSqlQuery query(db_);
        for (const QString &sql : {
                 QStringLiteral("DELETE FROM user_tags"),
                 QStringLiteral("DELETE FROM user_managers"),
                 QStringLiteral("DELETE FROM user_details"),
                 QStringLiteral("DELETE FROM users"),
                 QStringLiteral("DELETE FROM tags"),
             }) {
            if (!query.exec(sql)) {
                setError(query.lastError().text());
                rollback();
                break;
            }
        }
    }

    if (ok) {
        QHash<qint64, QString> tagNames;
        for (const UserRow &user : users) {
            for (const UserTag &tag : user.tags)
                tagNames.insert(tag.id, tag.name);
        }

        QSqlQuery tagQuery(db_);
        tagQuery.prepare(QStringLiteral("INSERT OR REPLACE INTO tags(id, name) VALUES (?, ?)"));
        for (auto it = tagNames.cbegin(); it != tagNames.cend() && ok; ++it) {
            tagQuery.addBindValue(it.key());
            tagQuery.addBindValue(it.value());
            if (!tagQuery.exec()) {
                setError(tagQuery.lastError().text());
                rollback();
            }
        }
    }

    if (ok) {
        QSqlQuery userQuery(db_);
        userQuery.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO users"
            "(id, created_at, updated_at, is_project, fetched_at, name, city, birthday, "
            " sex, client_state_id, adv_source_id, create_source_id, phone, email) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        for (const UserRow &user : users) {
            userQuery.addBindValue(user.id);
            userQuery.addBindValue(dateOrNull(user.createdAt));
            userQuery.addBindValue(dateOrNull(user.updatedAt));
            userQuery.addBindValue(projectIds.contains(user.id) ? 1 : 0);
            userQuery.addBindValue(fetchedAt);
            userQuery.addBindValue(user.name);
            userQuery.addBindValue(user.city);
            userQuery.addBindValue(user.birthday);
            userQuery.addBindValue(user.sex);
            userQuery.addBindValue(user.clientStateId >= 0 ? QVariant(user.clientStateId) : QVariant());
            userQuery.addBindValue(user.advSourceId >= 0 ? QVariant(user.advSourceId) : QVariant());
            userQuery.addBindValue(user.createSourceId >= 0 ? QVariant(user.createSourceId) : QVariant());
            userQuery.addBindValue(user.phone.isEmpty() ? QVariant() : QVariant(user.phone));
            userQuery.addBindValue(user.email.isEmpty() ? QVariant() : QVariant(user.email));
            if (!userQuery.exec()) {
                setError(userQuery.lastError().text());
                rollback();
                break;
            }
        }
    }

    if (ok) {
        QSqlQuery detailQuery(db_);
        detailQuery.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO user_details"
            "(user_id, attributes_json, filials_json, links_json) VALUES (?, ?, ?, ?)"));
        for (const UserRow &user : users) {
            detailQuery.addBindValue(user.id);
            detailQuery.addBindValue(userAttributesJson(user));
            detailQuery.addBindValue(userFilialsJson(user));
            detailQuery.addBindValue(userLinksJson(user));
            if (!detailQuery.exec()) {
                setError(detailQuery.lastError().text());
                rollback();
                break;
            }
        }
    }

    if (ok) {
        QSqlQuery pairQuery(db_);
        pairQuery.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO user_tags(user_id, tag_id) VALUES (?, ?)"));
        for (const UserRow &user : users) {
            for (const UserTag &tag : user.tags) {
                pairQuery.addBindValue(user.id);
                pairQuery.addBindValue(tag.id);
                if (!pairQuery.exec()) {
                    setError(pairQuery.lastError().text());
                    rollback();
                    break;
                }
            }
            if (!ok)
                break;
        }
    }

    if (ok) {
        QSqlQuery managerQuery(db_);
        managerQuery.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO user_managers(user_id, manager_id) VALUES (?, ?)"));
        for (const UserRow &user : users) {
            for (qint64 managerId : user.managerIds) {
                managerQuery.addBindValue(user.id);
                managerQuery.addBindValue(managerId);
                if (!managerQuery.exec()) {
                    setError(managerQuery.lastError().text());
                    rollback();
                    break;
                }
            }
            if (!ok)
                break;
        }
    }

    if (ok) {
        QSqlQuery cleanup(db_);
        for (const QString &sql : {
                 QStringLiteral(
                     "DELETE FROM participant_notes WHERE NOT EXISTS "
                     "(SELECT 1 FROM users u WHERE u.id = participant_notes.user_id)"),
                 QStringLiteral(
                     "DELETE FROM local_user_tags WHERE NOT EXISTS "
                     "(SELECT 1 FROM users u WHERE u.id = local_user_tags.user_id)"),
                 QStringLiteral(
                     "DELETE FROM participant_work WHERE NOT EXISTS "
                     "(SELECT 1 FROM users u WHERE u.id = participant_work.user_id)"),
             }) {
            if (!cleanup.exec(sql)) {
                setError(cleanup.lastError().text());
                rollback();
                break;
            }
        }
    }

    if (!ok)
        return false;

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::upsertUsers(const QVector<UserRow> &users, const QSet<qint64> &projectIds)
{
    if (!isOpen())
        return false;
    if (users.isEmpty())
        return true;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    bool ok = true;
    const QString fetchedAt = nowIso();

    auto fail = [this, &ok](const QString &message) {
        setError(message);
        ok = false;
        db_.rollback();
    };

    const int chunkSize = 400;
    for (int start = 0; start < users.size() && ok; start += chunkSize) {
        const int end = qMin(start + chunkSize, users.size());
        QStringList ids;
        ids.reserve(end - start);
        for (int i = start; i < end; ++i)
            ids.append(QString::number(users.at(i).id));

        QSqlQuery query(db_);
        const QString sql = QStringLiteral("DELETE FROM user_tags WHERE user_id IN (%1)")
                                .arg(ids.join(QLatin1Char(',')));
        if (!query.exec(sql)) {
            fail(query.lastError().text());
            break;
        }
        if (!query.exec(QStringLiteral("DELETE FROM user_managers WHERE user_id IN (%1)")
                            .arg(ids.join(QLatin1Char(','))))) {
            fail(query.lastError().text());
            break;
        }
        if (!query.exec(QStringLiteral("DELETE FROM user_details WHERE user_id IN (%1)")
                            .arg(ids.join(QLatin1Char(','))))) {
            fail(query.lastError().text());
            break;
        }
    }

    if (ok) {
        QHash<qint64, QString> tagNames;
        for (const UserRow &user : users) {
            for (const UserTag &tag : user.tags)
                tagNames.insert(tag.id, tag.name);
        }

        QSqlQuery tagQuery(db_);
        tagQuery.prepare(QStringLiteral("INSERT OR REPLACE INTO tags(id, name) VALUES (?, ?)"));
        for (auto it = tagNames.cbegin(); it != tagNames.cend() && ok; ++it) {
            tagQuery.addBindValue(it.key());
            tagQuery.addBindValue(it.value());
            if (!tagQuery.exec())
                fail(tagQuery.lastError().text());
        }
    }

    if (ok) {
        QSqlQuery userQuery(db_);
        userQuery.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO users"
            "(id, created_at, updated_at, is_project, fetched_at, name, city, birthday, "
            " sex, client_state_id, adv_source_id, create_source_id, phone, email) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
        for (const UserRow &user : users) {
            userQuery.addBindValue(user.id);
            userQuery.addBindValue(dateOrNull(user.createdAt));
            userQuery.addBindValue(dateOrNull(user.updatedAt));
            userQuery.addBindValue(projectIds.contains(user.id) ? 1 : 0);
            userQuery.addBindValue(fetchedAt);
            userQuery.addBindValue(user.name);
            userQuery.addBindValue(user.city);
            userQuery.addBindValue(user.birthday);
            userQuery.addBindValue(user.sex);
            userQuery.addBindValue(user.clientStateId >= 0 ? QVariant(user.clientStateId) : QVariant());
            userQuery.addBindValue(user.advSourceId >= 0 ? QVariant(user.advSourceId) : QVariant());
            userQuery.addBindValue(user.createSourceId >= 0 ? QVariant(user.createSourceId) : QVariant());
            userQuery.addBindValue(user.phone.isEmpty() ? QVariant() : QVariant(user.phone));
            userQuery.addBindValue(user.email.isEmpty() ? QVariant() : QVariant(user.email));
            if (!userQuery.exec()) {
                fail(userQuery.lastError().text());
                break;
            }
        }
    }

    if (ok) {
        QSqlQuery detailQuery(db_);
        detailQuery.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO user_details"
            "(user_id, attributes_json, filials_json, links_json) VALUES (?, ?, ?, ?)"));
        for (const UserRow &user : users) {
            detailQuery.addBindValue(user.id);
            detailQuery.addBindValue(userAttributesJson(user));
            detailQuery.addBindValue(userFilialsJson(user));
            detailQuery.addBindValue(userLinksJson(user));
            if (!detailQuery.exec()) {
                fail(detailQuery.lastError().text());
                break;
            }
        }
    }

    if (ok) {
        QSqlQuery pairQuery(db_);
        pairQuery.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO user_tags(user_id, tag_id) VALUES (?, ?)"));
        for (const UserRow &user : users) {
            for (const UserTag &tag : user.tags) {
                pairQuery.addBindValue(user.id);
                pairQuery.addBindValue(tag.id);
                if (!pairQuery.exec()) {
                    fail(pairQuery.lastError().text());
                    break;
                }
            }
            if (!ok)
                break;
        }
    }

    if (ok) {
        QSqlQuery managerQuery(db_);
        managerQuery.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO user_managers(user_id, manager_id) VALUES (?, ?)"));
        for (const UserRow &user : users) {
            for (qint64 managerId : user.managerIds) {
                managerQuery.addBindValue(user.id);
                managerQuery.addBindValue(managerId);
                if (!managerQuery.exec()) {
                    fail(managerQuery.lastError().text());
                    break;
                }
            }
            if (!ok)
                break;
        }
    }

    if (!ok)
        return false;

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::setProjectUsers(const QSet<qint64> &projectUserIds)
{
    if (!isOpen())
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery reset(db_);
    if (!reset.exec(QStringLiteral("UPDATE users SET is_project = 0"))) {
        setError(reset.lastError().text());
        db_.rollback();
        return false;
    }

    QSqlQuery mark(db_);
    mark.prepare(QStringLiteral("UPDATE users SET is_project = 1 WHERE id = ?"));
    for (qint64 userId : projectUserIds) {
        mark.addBindValue(userId);
        if (!mark.exec()) {
            setError(mark.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::replaceManagers(const QVector<ManagerRow> &managers)
{
    if (!isOpen())
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("DELETE FROM managers"))) {
        setError(query.lastError().text());
        db_.rollback();
        return false;
    }

    QSqlQuery insert(db_);
    insert.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO managers(id, created_at, fetched_at, name) "
        "VALUES (?, ?, ?, ?)"));
    const QString fetchedAt = nowIso();
    for (const ManagerRow &manager : managers) {
        insert.addBindValue(manager.id);
        insert.addBindValue(dateOrNull(manager.createdAt));
        insert.addBindValue(fetchedAt);
        insert.addBindValue(manager.name);
        if (!insert.exec()) {
            setError(insert.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::replaceReference(const QString &table, const QVector<ReferenceRow> &rows)
{
    if (!isOpen() || !isReferenceTable(table))
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("DELETE FROM %1").arg(table))) {
        setError(query.lastError().text());
        db_.rollback();
        return false;
    }

    QSqlQuery insert(db_);
    insert.prepare(QStringLiteral("INSERT OR REPLACE INTO %1(id, name) VALUES (?, ?)").arg(table));
    for (const ReferenceRow &row : rows) {
        insert.addBindValue(row.id);
        insert.addBindValue(row.name);
        if (!insert.exec()) {
            setError(insert.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

QVector<UserRow> Database::selectedUsers(const QVector<qint64> &tagIds) const
{
    QVector<UserRow> result;
    if (!isOpen() || tagIds.isEmpty())
        return result;

    QStringList ids;
    ids.reserve(tagIds.size());
    for (qint64 id : tagIds)
        ids.append(QString::number(id));

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT DISTINCT u.id, u.created_at, u.updated_at, u.is_project, u.name, u.city, "
        " u.birthday, u.sex, u.client_state_id, u.adv_source_id, u.create_source_id, "
        " u.phone, u.email "
        "FROM users u JOIN user_tags ut ON ut.user_id = u.id "
        "WHERE ut.tag_id IN (%1) ORDER BY u.id")
                            .arg(ids.join(QLatin1Char(',')));
    if (!query.exec(sql))
        return result;

    while (query.next()) {
        UserRow row;
        row.id = query.value(0).toLongLong();
        row.createdAt = parseIsoDateTime(query.value(1).toString());
        row.updatedAt = parseIsoDateTime(query.value(2).toString());
        row.isProject = query.value(3).toInt() != 0;
        row.name = query.value(4).toString();
        row.city = query.value(5).toString();
        row.birthday = query.value(6).toString();
        row.sex = query.value(7).toString();
        row.clientStateId = query.value(8).isNull() ? -1 : query.value(8).toInt();
        row.advSourceId = query.value(9).isNull() ? -1 : query.value(9).toInt();
        row.createSourceId = query.value(10).isNull() ? -1 : query.value(10).toInt();
        row.phone = query.value(11).toString();
        row.email = query.value(12).toString();
        result.append(row);
    }
    return result;
}

QVector<UserRow> Database::allUsers() const
{
    QVector<UserRow> result;
    if (!isOpen())
        return result;

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT id, created_at, updated_at, is_project, name, city, birthday, sex, "
        " client_state_id, adv_source_id, create_source_id, phone, email "
        "FROM users ORDER BY id");
    if (!query.exec(sql))
        return result;

    while (query.next()) {
        UserRow row;
        row.id = query.value(0).toLongLong();
        row.createdAt = parseIsoDateTime(query.value(1).toString());
        row.updatedAt = parseIsoDateTime(query.value(2).toString());
        row.isProject = query.value(3).toInt() != 0;
        row.name = query.value(4).toString();
        row.city = query.value(5).toString();
        row.birthday = query.value(6).toString();
        row.sex = query.value(7).toString();
        row.clientStateId = query.value(8).isNull() ? -1 : query.value(8).toInt();
        row.advSourceId = query.value(9).isNull() ? -1 : query.value(9).toInt();
        row.createSourceId = query.value(10).isNull() ? -1 : query.value(10).toInt();
        row.phone = query.value(11).toString();
        row.email = query.value(12).toString();
        result.append(row);
    }
    return result;
}

UserRow Database::userById(qint64 id) const
{
    UserRow row;
    if (!isOpen() || id <= 0)
        return row;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT id, created_at, updated_at, is_project, name, city, birthday, sex, "
        " client_state_id, adv_source_id, create_source_id, phone, email "
        "FROM users WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next())
        return row;

    row.id = query.value(0).toLongLong();
    row.createdAt = parseIsoDateTime(query.value(1).toString());
    row.updatedAt = parseIsoDateTime(query.value(2).toString());
    row.isProject = query.value(3).toInt() != 0;
    row.name = query.value(4).toString();
    row.city = query.value(5).toString();
    row.birthday = query.value(6).toString();
    row.sex = query.value(7).toString();
    row.clientStateId = query.value(8).isNull() ? -1 : query.value(8).toInt();
    row.advSourceId = query.value(9).isNull() ? -1 : query.value(9).toInt();
    row.createSourceId = query.value(10).isNull() ? -1 : query.value(10).toInt();
    row.phone = query.value(11).toString();
    row.email = query.value(12).toString();
    return row;
}

QVariantMap Database::userDetails(qint64 id) const
{
    QVariantMap result;
    if (!isOpen() || id <= 0)
        return result;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT attributes_json, filials_json, links_json FROM user_details WHERE user_id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next())
        return result;

    const QJsonDocument attributes = QJsonDocument::fromJson(query.value(0).toByteArray());
    const QJsonDocument filials = QJsonDocument::fromJson(query.value(1).toByteArray());
    const QJsonDocument links = QJsonDocument::fromJson(query.value(2).toByteArray());
    result.insert(QStringLiteral("attributes"), attributes.array().toVariantList());
    result.insert(QStringLiteral("filials"), filials.array().toVariantList());
    result.insert(QStringLiteral("links"), links.object().toVariantMap());
    return result;
}

bool Database::deleteUser(qint64 id)
{
    if (!isOpen() || id <= 0)
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    for (const QString &sql : {
             QStringLiteral("DELETE FROM participant_notes WHERE user_id = ?"),
             QStringLiteral("DELETE FROM local_user_tags WHERE user_id = ?"),
             QStringLiteral("DELETE FROM participant_work WHERE user_id = ?"),
             QStringLiteral("DELETE FROM user_details WHERE user_id = ?"),
             QStringLiteral("DELETE FROM user_managers WHERE user_id = ?"),
             QStringLiteral("DELETE FROM user_tags WHERE user_id = ?"),
             QStringLiteral("DELETE FROM users WHERE id = ?"),
         }) {
        QSqlQuery query(db_);
        query.prepare(sql);
        query.addBindValue(id);
        if (!query.exec()) {
            setError(query.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

QHash<qint64, QVector<UserTag>> Database::tagsForUsers(const QVector<qint64> &userIds) const
{
    QHash<qint64, QVector<UserTag>> result;
    if (!isOpen() || userIds.isEmpty())
        return result;

    const int chunkSize = 500;
    for (int start = 0; start < userIds.size(); start += chunkSize) {
        const int end = qMin(start + chunkSize, userIds.size());
        QStringList ids;
        ids.reserve(end - start);
        for (int i = start; i < end; ++i)
            ids.append(QString::number(userIds.at(i)));

        QSqlQuery query(db_);
        const QString sql = QStringLiteral(
            "SELECT ut.user_id, t.id, t.name FROM user_tags ut "
            "JOIN tags t ON t.id = ut.tag_id "
            "WHERE ut.user_id IN (%1) ORDER BY t.name")
                                .arg(ids.join(QLatin1Char(',')));
        if (!query.exec(sql))
            continue;

        while (query.next()) {
            const qint64 userId = query.value(0).toLongLong();
            UserTag tag;
            tag.id = query.value(1).toLongLong();
            tag.name = query.value(2).toString();
            result[userId].append(tag);
        }
    }
    return result;
}

QHash<qint64, QString> Database::referenceMap(const QString &table) const
{
    QHash<qint64, QString> result;
    if (!isOpen() || !isReferenceTable(table))
        return result;

    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT id, name FROM %1").arg(table)))
        return result;
    while (query.next())
        result.insert(query.value(0).toLongLong(), query.value(1).toString());
    return result;
}

QVector<NoteRow> Database::notesForUser(qint64 userId) const
{
    QVector<NoteRow> result;
    if (!isOpen() || userId <= 0)
        return result;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT id, user_id, author, body, created_at, updated_at "
        "FROM participant_notes WHERE user_id = ? "
        "ORDER BY created_at DESC, id DESC"));
    query.addBindValue(userId);
    if (!query.exec())
        return result;

    while (query.next()) {
        NoteRow note;
        note.id = query.value(0).toLongLong();
        note.userId = query.value(1).toLongLong();
        note.author = query.value(2).toString();
        note.body = query.value(3).toString();
        note.createdAt = parseIsoDateTime(query.value(4).toString());
        note.updatedAt = parseIsoDateTime(query.value(5).toString());
        result.append(note);
    }
    return result;
}

QHash<qint64, int> Database::noteCounts() const
{
    QHash<qint64, int> result;
    if (!isOpen())
        return result;

    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral(
            "SELECT user_id, COUNT(*) FROM participant_notes GROUP BY user_id")))
        return result;

    while (query.next())
        result.insert(query.value(0).toLongLong(), query.value(1).toInt());
    return result;
}

NoteRow Database::noteById(qint64 noteId) const
{
    NoteRow note;
    if (!isOpen() || noteId <= 0)
        return note;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT id, user_id, author, body, created_at, updated_at "
        "FROM participant_notes WHERE id = ?"));
    query.addBindValue(noteId);
    if (!query.exec() || !query.next())
        return note;

    note.id = query.value(0).toLongLong();
    note.userId = query.value(1).toLongLong();
    note.author = query.value(2).toString();
    note.body = query.value(3).toString();
    note.createdAt = parseIsoDateTime(query.value(4).toString());
    note.updatedAt = parseIsoDateTime(query.value(5).toString());
    return note;
}

bool Database::addNote(qint64 userId, const QString &author, const QString &body, NoteRow *created)
{
    if (!isOpen() || userId <= 0 || body.trimmed().isEmpty())
        return false;

    const QString timestamp = nowIso();
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT INTO participant_notes(user_id, author, body, created_at, updated_at) "
        "VALUES (?, ?, ?, ?, ?)"));
    query.addBindValue(userId);
    query.addBindValue(author.isEmpty() ? QStringLiteral("Куратор") : author);
    query.addBindValue(body.trimmed());
    query.addBindValue(timestamp);
    query.addBindValue(timestamp);
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }

    if (created) {
        created->id = query.lastInsertId().toLongLong();
        created->userId = userId;
        created->author = author.isEmpty() ? QStringLiteral("Куратор") : author;
        created->body = body.trimmed();
        created->createdAt = parseIsoDateTime(timestamp);
        created->updatedAt = created->createdAt;
    }
    return true;
}

bool Database::updateNote(qint64 noteId, const QString &body)
{
    if (!isOpen() || noteId <= 0 || body.trimmed().isEmpty())
        return false;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "UPDATE participant_notes SET body = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(body.trimmed());
    query.addBindValue(nowIso());
    query.addBindValue(noteId);
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool Database::deleteNote(qint64 noteId)
{
    if (!isOpen() || noteId <= 0)
        return false;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral("DELETE FROM participant_notes WHERE id = ?"));
    query.addBindValue(noteId);
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }
    return query.numRowsAffected() > 0;
}

QHash<qint64, QStringList> Database::localTagsForUsers(const QVector<qint64> &userIds) const
{
    QHash<qint64, QStringList> result;
    if (!isOpen() || userIds.isEmpty())
        return result;

    QStringList ids;
    ids.reserve(userIds.size());
    for (qint64 id : userIds)
        ids.append(QString::number(id));

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT lut.user_id, t.name FROM local_user_tags lut "
        "JOIN tags t ON t.id = lut.tag_id "
        "WHERE lut.user_id IN (%1) ORDER BY t.name")
                            .arg(ids.join(QLatin1Char(',')));
    if (!query.exec(sql))
        return result;

    while (query.next())
        result[query.value(0).toLongLong()].append(query.value(1).toString());
    return result;
}

QSet<qint64> Database::inWorkUserIds() const
{
    QSet<qint64> result;
    if (!isOpen())
        return result;

    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral(
            "SELECT user_id FROM participant_work WHERE in_work = 1")))
        return result;
    while (query.next())
        result.insert(query.value(0).toLongLong());
    return result;
}

bool Database::addLocalTags(const QVector<qint64> &userIds, qint64 tagId)
{
    if (!isOpen() || userIds.isEmpty() || tagId <= 0)
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO local_user_tags(user_id, tag_id, added_at) VALUES (?, ?, ?)"));
    for (qint64 userId : userIds) {
        query.bindValue(0, userId);
        query.bindValue(1, tagId);
        query.bindValue(2, nowIso());
        if (!query.exec()) {
            setError(query.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        return false;
    }
    return true;
}

bool Database::setUserTags(qint64 userId, const QVector<qint64> &tagIds, bool isProject)
{
    if (!isOpen() || userId <= 0)
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery clear(db_);
    clear.prepare(QStringLiteral("DELETE FROM user_tags WHERE user_id = ?"));
    clear.addBindValue(userId);
    if (!clear.exec()) {
        setError(clear.lastError().text());
        db_.rollback();
        return false;
    }

    QSqlQuery insert(db_);
    insert.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO user_tags(user_id, tag_id) VALUES (?, ?)"));
    for (qint64 tagId : tagIds) {
        insert.bindValue(0, userId);
        insert.bindValue(1, tagId);
        if (!insert.exec()) {
            setError(insert.lastError().text());
            db_.rollback();
            return false;
        }
    }

    QSqlQuery project(db_);
    project.prepare(QStringLiteral("UPDATE users SET is_project = ? WHERE id = ?"));
    project.addBindValue(isProject ? 1 : 0);
    project.addBindValue(userId);
    if (!project.exec()) {
        setError(project.lastError().text());
        db_.rollback();
        return false;
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::setUsersInWork(const QVector<qint64> &userIds, bool inWork)
{
    if (!isOpen() || userIds.isEmpty())
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery query(db_);
    query.prepare(inWork
                      ? QStringLiteral(
                            "INSERT OR REPLACE INTO participant_work(user_id, in_work, updated_at) "
                            "VALUES (?, 1, ?)")
                      : QStringLiteral("DELETE FROM participant_work WHERE user_id = ?"));
    for (qint64 userId : userIds) {
        query.bindValue(0, userId);
        if (inWork)
            query.bindValue(1, nowIso());
        if (!query.exec()) {
            setError(query.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        return false;
    }
    return true;
}

QVector<QDate> Database::createdDatesForTags(const QVector<qint64> &tagIds) const
{
    QVector<QDate> result;
    if (!isOpen() || tagIds.isEmpty())
        return result;

    QStringList ids;
    ids.reserve(tagIds.size());
    for (qint64 id : tagIds)
        ids.append(QString::number(id));

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT DISTINCT u.created_at FROM users u "
        "JOIN user_tags ut ON ut.user_id = u.id "
        "WHERE ut.tag_id IN (%1) AND u.created_at IS NOT NULL")
                            .arg(ids.join(QLatin1Char(',')));
    if (!query.exec(sql))
        return result;

    while (query.next()) {
        const QDate day = parseIsoDate(query.value(0).toString());
        if (day.isValid())
            result.append(day);
    }
    return result;
}

QVector<QDate> Database::allUserCreatedDates() const
{
    QVector<QDate> result;
    if (!isOpen())
        return result;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT created_at FROM users WHERE created_at IS NOT NULL")))
        return result;
    while (query.next()) {
        const QDate day = parseIsoDate(query.value(0).toString());
        if (day.isValid())
            result.append(day);
    }
    return result;
}

QVector<QDate> Database::projectCreatedDates() const
{
    QVector<QDate> result;
    if (!isOpen())
        return result;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral(
            "SELECT created_at FROM users WHERE is_project = 1 AND created_at IS NOT NULL")))
        return result;
    while (query.next()) {
        const QDate day = parseIsoDate(query.value(0).toString());
        if (day.isValid())
            result.append(day);
    }
    return result;
}

QVector<QDate> Database::managerCreatedDates() const
{
    QVector<QDate> result;
    if (!isOpen())
        return result;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT created_at FROM managers WHERE created_at IS NOT NULL")))
        return result;
    while (query.next()) {
        const QDate day = parseIsoDate(query.value(0).toString());
        if (day.isValid())
            result.append(day);
    }
    return result;
}

QVector<QDate> Database::managerCreatedDatesForIds(const QSet<qint64> &managerIds) const
{
    QVector<QDate> result;
    if (!isOpen() || managerIds.isEmpty())
        return result;

    QStringList ids;
    ids.reserve(managerIds.size());
    for (qint64 id : managerIds)
        ids.append(QString::number(id));

    QSqlQuery query(db_);
    const QString sql = QStringLiteral(
        "SELECT created_at FROM managers WHERE id IN (%1) AND created_at IS NOT NULL")
                            .arg(ids.join(QLatin1Char(',')));
    if (!query.exec(sql))
        return result;
    while (query.next()) {
        const QDate day = parseIsoDate(query.value(0).toString());
        if (day.isValid())
            result.append(day);
    }
    return result;
}

bool Database::upsertSnapshot(const SnapshotRow &row)
{
    if (!isOpen() || !row.date.isValid())
        return false;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT INTO snapshots"
        "(snapshot_date, taken_at, project_users, total_users, volunteers, source) "
        "VALUES (?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(snapshot_date) DO UPDATE SET "
        "taken_at = excluded.taken_at, project_users = excluded.project_users, "
        "total_users = excluded.total_users, volunteers = excluded.volunteers, "
        "source = excluded.source"));
    query.addBindValue(row.date.toString(Qt::ISODate));
    query.addBindValue(row.takenAt.isValid() ? toIsoDateTime(row.takenAt) : nowIso());
    query.addBindValue(row.projectUsers);
    query.addBindValue(row.totalUsers);
    query.addBindValue(row.volunteers);
    query.addBindValue(row.source.isEmpty() ? QStringLiteral("live") : row.source);
    if (!query.exec()) {
        setError(query.lastError().text());
        return false;
    }
    return true;
}

bool Database::insertSnapshots(const QVector<SnapshotRow> &rows)
{
    if (!isOpen() || rows.isEmpty())
        return true;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO snapshots"
        "(snapshot_date, taken_at, project_users, total_users, volunteers, source) "
        "VALUES (?, ?, ?, ?, ?, ?)"));
    for (const SnapshotRow &row : rows) {
        if (!row.date.isValid())
            continue;
        query.addBindValue(row.date.toString(Qt::ISODate));
        query.addBindValue(row.takenAt.isValid() ? toIsoDateTime(row.takenAt) : nowIso());
        query.addBindValue(row.projectUsers);
        query.addBindValue(row.totalUsers);
        query.addBindValue(row.volunteers);
        query.addBindValue(row.source.isEmpty() ? QStringLiteral("backfill") : row.source);
        if (!query.exec()) {
            setError(query.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::replaceSnapshots(const QVector<SnapshotRow> &rows)
{
    if (!isOpen())
        return false;

    if (!db_.transaction()) {
        setError(db_.lastError().text());
        return false;
    }

    QSqlQuery clear(db_);
    if (!clear.exec(QStringLiteral("DELETE FROM snapshots"))) {
        setError(clear.lastError().text());
        db_.rollback();
        return false;
    }

    QSqlQuery insert(db_);
    insert.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO snapshots"
        "(snapshot_date, taken_at, project_users, total_users, volunteers, source) "
        "VALUES (?, ?, ?, ?, ?, ?)"));
    for (const SnapshotRow &row : rows) {
        if (!row.date.isValid())
            continue;
        insert.addBindValue(row.date.toString(Qt::ISODate));
        insert.addBindValue(row.takenAt.isValid() ? toIsoDateTime(row.takenAt) : nowIso());
        insert.addBindValue(row.projectUsers);
        insert.addBindValue(row.totalUsers);
        insert.addBindValue(row.volunteers);
        insert.addBindValue(row.source.isEmpty() ? QStringLiteral("backfill") : row.source);
        if (!insert.exec()) {
            setError(insert.lastError().text());
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit()) {
        setError(db_.lastError().text());
        db_.rollback();
        return false;
    }
    return true;
}

bool Database::latestSnapshot(SnapshotRow *row) const
{
    if (!isOpen())
        return false;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT * FROM snapshots ORDER BY snapshot_date DESC LIMIT 1")))
        return false;
    if (!query.next())
        return false;

    if (row) {
        row->date = parseIsoDate(query.value(QStringLiteral("snapshot_date")).toString());
        row->takenAt = parseIsoDateTime(query.value(QStringLiteral("taken_at")).toString());
        row->projectUsers = query.value(QStringLiteral("project_users")).toInt();
        row->totalUsers = query.value(QStringLiteral("total_users")).toInt();
        row->volunteers = query.value(QStringLiteral("volunteers")).toInt();
        row->source = query.value(QStringLiteral("source")).toString();
    }
    return true;
}

bool Database::snapshotBefore(const QDate &day, SnapshotRow *row) const
{
    if (!isOpen() || !day.isValid())
        return false;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT * FROM snapshots WHERE snapshot_date < ? "
        "ORDER BY snapshot_date DESC LIMIT 1"));
    query.addBindValue(day.toString(Qt::ISODate));
    if (!query.exec() || !query.next())
        return false;

    if (row) {
        row->date = parseIsoDate(query.value(QStringLiteral("snapshot_date")).toString());
        row->takenAt = parseIsoDateTime(query.value(QStringLiteral("taken_at")).toString());
        row->projectUsers = query.value(QStringLiteral("project_users")).toInt();
        row->totalUsers = query.value(QStringLiteral("total_users")).toInt();
        row->volunteers = query.value(QStringLiteral("volunteers")).toInt();
        row->source = query.value(QStringLiteral("source")).toString();
    }
    return true;
}

QVector<SnapshotRow> Database::snapshots(const QDate &start, const QDate &end) const
{
    QVector<SnapshotRow> result;
    if (!isOpen() || !start.isValid() || !end.isValid())
        return result;

    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "SELECT * FROM snapshots WHERE snapshot_date BETWEEN ? AND ? "
        "ORDER BY snapshot_date ASC"));
    query.addBindValue(start.toString(Qt::ISODate));
    query.addBindValue(end.toString(Qt::ISODate));
    if (!query.exec())
        return result;

    while (query.next()) {
        SnapshotRow row;
        row.date = parseIsoDate(query.value(QStringLiteral("snapshot_date")).toString());
        row.takenAt = parseIsoDateTime(query.value(QStringLiteral("taken_at")).toString());
        row.projectUsers = query.value(QStringLiteral("project_users")).toInt();
        row.totalUsers = query.value(QStringLiteral("total_users")).toInt();
        row.volunteers = query.value(QStringLiteral("volunteers")).toInt();
        row.source = query.value(QStringLiteral("source")).toString();
        result.append(row);
    }
    return result;
}

QDate Database::minSnapshotDate() const
{
    if (!isOpen())
        return {};
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT MIN(snapshot_date) FROM snapshots")) || !query.next())
        return {};
    return parseIsoDate(query.value(0).toString());
}
