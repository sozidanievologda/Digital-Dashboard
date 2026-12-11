#include "controller.h"

#include "crmclient.h"

#include <QCollator>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSet>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace {

constexpr int kMaxHistoryDays = 730;
constexpr int kParticipantPageSize = 200;

QStringList idsToStrings(const QVector<qint64> &ids)
{
    QStringList result;
    result.reserve(ids.size());
    for (qint64 id : ids)
        result.append(QString::number(id));
    return result;
}

QVector<qint64> stringsToIds(const QStringList &values)
{
    QVector<qint64> ids;
    ids.reserve(values.size());
    for (const QString &value : values) {
        bool ok = false;
        const qint64 id = value.toLongLong(&ok);
        if (ok)
            ids.append(id);
    }
    return ids;
}

QVector<qint64> variantIds(const QVariantList &values)
{
    QVector<qint64> ids;
    ids.reserve(values.size());
    for (const QVariant &value : values) {
        bool ok = false;
        const qint64 id = value.toLongLong(&ok);
        if (ok && id > 0)
            ids.append(id);
    }
    return ids;
}

QString normalizedFilter(const QVariantMap &filters, const QString &key)
{
    const QString value = filters.value(key).toString().trimmed();
    return value.isEmpty() ? QStringLiteral("all") : value;
}

UserWriteData writeDataFromMap(const QVariantMap &values)
{
    UserWriteData data;
    data.id = values.value(QStringLiteral("id")).toLongLong();

    const QStringList textFields = {
        QStringLiteral("name"), QStringLiteral("phone"), QStringLiteral("email"),
        QStringLiteral("city"), QStringLiteral("birthday"), QStringLiteral("sex"),
    };
    for (const QString &field : textFields) {
        if (!values.contains(field))
            continue;
        const QString value = values.value(field).toString().trimmed();
        if (field == QLatin1String("name"))
            data.name = value;
        else if (field == QLatin1String("phone"))
            data.phone = value;
        else if (field == QLatin1String("email"))
            data.email = value;
        else if (field == QLatin1String("city"))
            data.city = value;
        else if (field == QLatin1String("birthday"))
            data.birthday = value;
        else
            data.sex = value;
        data.fields.insert(field);
    }

    if (values.contains(QStringLiteral("clientStateId"))) {
        data.clientStateId = values.value(QStringLiteral("clientStateId")).toInt();
        data.fields.insert(QStringLiteral("clientStateId"));
    }
    if (values.contains(QStringLiteral("advSourceId"))) {
        data.advSourceId = values.value(QStringLiteral("advSourceId")).toInt();
        data.fields.insert(QStringLiteral("advSourceId"));
    }
    return data;
}

QDate startOfMonth(const QDate &date)
{
    return QDate(date.year(), date.month(), 1);
}

int periodToDays(const QString &period, bool *ok)
{
    if (ok)
        *ok = true;
    if (period == QLatin1String("7d"))
        return 7;
    if (period == QLatin1String("30d"))
        return 30;
    if (period == QLatin1String("90d") || period == QLatin1String("quarter"))
        return 90;
    if (period == QLatin1String("1m"))
        return 30;
    if (period == QLatin1String("3m"))
        return 90;
    if (period == QLatin1String("6m"))
        return 180;
    if (period == QLatin1String("12m"))
        return 365;
    if (ok)
        *ok = false;
    return 0;
}

QString csvCell(QString value)
{
    if (value.startsWith(QLatin1Char('=')) || value.startsWith(QLatin1Char('+'))
        || value.startsWith(QLatin1Char('-')) || value.startsWith(QLatin1Char('@'))) {
        value.prepend(QLatin1Char('\''));
    }

    if (value.contains(QLatin1Char(';')) || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'))) {
        value.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        value = QLatin1Char('"') + value + QLatin1Char('"');
    }
    return value;
}

QString normalizeSearchText(const QString &text)
{
    const QString folded = text.toCaseFolded();
    QString normalized;
    normalized.reserve(folded.size());
    bool pendingSpace = false;

    for (QChar character : folded) {
        if (character == QChar(0x0451))
            character = QChar(0x0435);

        if (character.isLetterOrNumber()) {
            if (pendingSpace && !normalized.isEmpty())
                normalized.append(QLatin1Char(' '));
            pendingSpace = false;
            normalized.append(character);
        } else {
            pendingSpace = true;
        }
    }
    return normalized;
}

QStringList searchWords(const QString &text)
{
    return normalizeSearchText(text).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

QString initialsForName(const QString &name)
{
    QString initials;
    const QStringList parts = normalizeSearchText(name).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (!part.isEmpty())
            initials.append(part.front());
    }
    return initials;
}

struct SearchFields
{
    QString name;
    QString city;
    QString tags;
    QString contacts;
    QString initials;
    QString haystack;
};

SearchFields buildSearchFields(const UserRow &user, const QVector<UserTag> &tags)
{
    SearchFields fields;
    fields.name = normalizeSearchText(user.name);
    fields.city = normalizeSearchText(user.city);

    QStringList tagNames;
    tagNames.reserve(tags.size());
    for (const UserTag &tag : tags)
        tagNames.append(tag.name);

    fields.tags = normalizeSearchText(tagNames.join(QLatin1Char(' ')));
    fields.contacts = normalizeSearchText(user.phone + QLatin1Char(' ') + user.email);
    fields.initials = initialsForName(user.name);
    fields.haystack = fields.name + QLatin1Char(' ') + fields.city + QLatin1Char(' ')
        + fields.tags + QLatin1Char(' ') + fields.contacts + QLatin1Char(' ') + fields.initials;
    return fields;
}

bool matchesSearch(const SearchFields &fields, const QStringList &tokens)
{
    for (const QString &token : tokens) {
        if (!token.isEmpty() && !fields.haystack.contains(token))
            return false;
    }
    return true;
}

bool containsAll(const QString &haystack, const QStringList &tokens)
{
    if (haystack.isEmpty())
        return false;
    for (const QString &token : tokens) {
        if (!token.isEmpty() && !haystack.contains(token))
            return false;
    }
    return true;
}

int searchScore(const SearchFields &fields, const QStringList &tokens)
{
    if (tokens.isEmpty())
        return 0;

    const QString phrase = tokens.join(QLatin1Char(' '));
    const QString compact = tokens.join(QString());
    int score = 0;

    if (fields.name == phrase)
        score += 1000;
    else if (!phrase.isEmpty() && fields.name.startsWith(phrase))
        score += 800;

    const QStringList nameParts = fields.name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (!nameParts.isEmpty() && !tokens.isEmpty() && nameParts.first().startsWith(tokens.first()))
        score += 500;

    if (!phrase.isEmpty() && fields.name.contains(phrase))
        score += 200;

    for (const QString &token : tokens) {
        if (!token.isEmpty() && fields.name.contains(token))
            score += 20;
    }

    if (!fields.initials.isEmpty() && !compact.isEmpty()) {
        if (fields.initials == compact)
            score += 400;
        else if (fields.initials.startsWith(compact))
            score += 250;
        else if (fields.initials.contains(compact))
            score += 150;
    }

    if (containsAll(fields.city, tokens))
        score += 80;
    if (containsAll(fields.tags, tokens))
        score += 60;
    if (containsAll(fields.contacts, tokens))
        score += 40;

    return score;
}

}

DashboardController::DashboardController(QObject *parent)
    : QObject(parent)
    , db_(QStringLiteral("ui"))
    , sync_(this)
{
    searchAllUsers_ = settings_.searchAllUsers();
    sync_.setConfigProvider([this]() { return settings_.syncConfig(); });

    connect(&sync_, &SyncService::runningChanged, this, [this]() {
        syncing_ = sync_.isRunning();
        if (syncing_) {
            syncProgress_ = 0;
            syncMessage_ = QStringLiteral("Подготовка к синхронизации…");
        }
        emit syncStateChanged();
    });

    connect(&sync_, &SyncService::progressChanged, this,
            [this](const QString &message, int percent) {
                syncMessage_ = message;
                syncProgress_ = qBound(0, percent, 100);
                emit syncStateChanged();
            });

    connect(&sync_, &SyncService::finished, this,
            [this](bool ok, const QString &error) {
                syncing_ = false;
                if (ok) {
                    syncProgress_ = 100;
                    syncMessage_ = QStringLiteral("Готово");
                    loadReferenceCache();
                    loadTagsAndSelection();
                    recomputeMetrics();
                    reloadParticipants();
                    ++dataRevision_;
                    emit dataRevisionChanged();
                    emit toast(QStringLiteral("Данные из CRM обновлены"), false);
                } else {
                    syncProgress_ = 0;
                    syncMessage_ = error;
                    lastError_ = error;
                    dataStatus_ = db_.countUsers() > 0 ? QStringLiteral("stale")
                                                      : QStringLiteral("error");
                    emit metricsChanged();
                    emit toast(QStringLiteral("Ошибка синхронизации: %1").arg(error), true);
                }
                emit syncStateChanged();
                emit syncFinished(ok, ok ? QString() : error);
            });

    connect(&refreshTimer_, &QTimer::timeout, this, [this]() {
        if (!syncing_ && apiKeyConfigured())
            syncNow(false);
    });

    connect(&statusTimer_, &QTimer::timeout, this, [this]() { recomputeMetrics(); });

    connect(&connectionWatcher_, &QFutureWatcher<QString>::finished, this, [this]() {
        checkingConnection_ = false;
        const QString error = connectionWatcher_.result();
        emit connectionStateChanged();
        emit connectionChecked(
            error.isEmpty(),
            error.isEmpty() ? QStringLiteral("Подключение установлено") : error);
    });

    connect(&participantWatcher_, &QFutureWatcher<UserMutationResult>::finished,
            this, [this]() { handleParticipantMutation(); });

    connect(&commentsWatcher_, &QFutureWatcher<UserCommentsResult>::finished, this, [this]() {
        const UserCommentsResult result = commentsWatcher_.result();
        const qint64 userId = commentsUserId_;
        QVariantList comments;
        if (result.ok) {
            const QHash<qint64, QString> managers = db_.referenceMap(QStringLiteral("managers"));
            for (const UserCommentRow &comment : result.comments) {
                QVariantMap item;
                item.insert(QStringLiteral("id"), comment.id);
                item.insert(QStringLiteral("body"), comment.comment);
                item.insert(QStringLiteral("showToUser"), comment.showToUser);
                item.insert(QStringLiteral("managerId"), comment.managerId);
                QString author = QStringLiteral("CRM");
                if (comment.managerId > 0) {
                    author = managers.value(comment.managerId);
                    if (author.isEmpty())
                        author = QStringLiteral("Сотрудник #%1").arg(comment.managerId);
                }
                item.insert(QStringLiteral("author"), author);
                item.insert(QStringLiteral("createdLabel"),
                            comment.createdAt.isValid()
                                ? comment.createdAt.toLocalTime().toString(
                                      QStringLiteral("dd.MM.yyyy, HH:mm"))
                                : QStringLiteral("—"));
                item.insert(QStringLiteral("edited"),
                            comment.updatedAt.isValid() && comment.createdAt.isValid()
                                && comment.createdAt.secsTo(comment.updatedAt) > 1);
                comments.append(item);
            }
        }
        emit participantCommentsLoaded(userId, comments, result.error);
    });

    connect(&commentMutationWatcher_, &QFutureWatcher<UserCommentMutationResult>::finished,
            this, [this]() { handleCommentMutation(); });
}

DashboardController::~DashboardController()
{
    refreshTimer_.stop();
    statusTimer_.stop();
}

void DashboardController::initialize(bool background)
{
    QString error;
    if (!db_.open(settings_.databasePath(), &error)) {
        lastError_ = error;
        dataStatus_ = QStringLiteral("error");
        emit metricsChanged();
        emit participantsChanged();
        emit settingsChanged();
        if (background)
            configureTimers();
        return;
    }

    refreshAfterDatabaseChange();
    if (background)
        configureTimers();
    emit settingsChanged();

    const bool detailsMigration = apiKeyConfigured() && db_.countUsers() > 0
        && db_.meta(QStringLiteral("user_details_version")) != QLatin1String("1");
    if (background && apiKeyConfigured()
        && (detailsMigration || dataStatus_ != QLatin1String("live"))) {
        QTimer::singleShot(800, this, [this, detailsMigration]() {
            if (!syncing_)
                syncNow(detailsMigration);
        });
    }
}

QString DashboardController::databasePath() const
{
    const QString path = db_.isOpen() ? db_.path() : settings_.databasePath();
    return path;
}

bool DashboardController::matchesProjectTag(const QString &name) const
{
    const QStringList names = settings_.projectTagNames();
    if (!names.isEmpty())
        return names.contains(name);
    const QString prefix = settings_.projectTagPrefix();
    return !prefix.isEmpty() && name.startsWith(prefix);
}

void DashboardController::loadReferenceCache()
{
    clientStatuses_ = db_.referenceMap(QStringLiteral("client_statuses"));
    advSources_ = db_.referenceMap(QStringLiteral("adv_sources"));
    createSources_ = db_.referenceMap(QStringLiteral("create_sources"));
}

void DashboardController::loadTagsAndSelection()
{
    allTags_ = db_.tagsWithCounts();
    customIds_ = db_.customTagIds();

    QVector<TagRow> projectTags;
    for (TagRow row : allTags_) {
        const bool prefix = matchesProjectTag(row.name);
        if (prefix || customIds_.contains(row.id)) {
            row.custom = customIds_.contains(row.id) && !prefix;
            projectTags.append(row);
        }
    }

    std::sort(projectTags.begin(), projectTags.end(), [](const TagRow &left, const TagRow &right) {
        if (left.users != right.users)
            return left.users > right.users;
        return left.name.localeAwareCompare(right.name) < 0;
    });

    QSet<qint64> available;
    for (const TagRow &row : projectTags)
        available.insert(row.id);

    const bool stored = settings_.hasStoredTagSelection();
    const QVector<qint64> storedIds = stringsToIds(settings_.selectedTagIds());
    QSet<qint64> selected;
    if (stored) {
        for (qint64 id : storedIds) {
            if (available.contains(id))
                selected.insert(id);
        }
        if (!storedIds.isEmpty() && selected.isEmpty() && !available.isEmpty())
            selected = available;
    } else {
        selected = available;
    }

    tags_.setTags(projectTags, selected);
    selectedIds_ = tags_.selectedIds();

    if (!stored) {
        if (!available.isEmpty())
            settings_.setSelectedTagIds(idsToStrings(selectedIds_));
    } else {
        QSet<qint64> persisted;
        for (qint64 id : storedIds)
            persisted.insert(id);
        QSet<qint64> current;
        for (qint64 id : selectedIds_)
            current.insert(id);
        if (persisted != current)
            settings_.setSelectedTagIds(idsToStrings(selectedIds_));
    }

    emit metricsChanged();
}

void DashboardController::persistSelection()
{
    selectedIds_ = tags_.selectedIds();
    settings_.setSelectedTagIds(idsToStrings(selectedIds_));
}

void DashboardController::recomputeMetrics()
{
    if (!db_.isOpen()) {
        projectUsers_ = 0;
        volunteers_ = 0;
        totalUsers_ = 0;
        dataStatus_ = QStringLiteral("error");
        lastUpdated_ = QStringLiteral("—");
        emit metricsChanged();
        return;
    }

    projectUsers_ = db_.countUsersForTags(selectedIds_);

    SnapshotRow snapshot;
    if (db_.latestSnapshot(&snapshot)) {
        volunteers_ = snapshot.volunteers;
        totalUsers_ = snapshot.totalUsers;
        if (snapshot.takenAt.isValid())
            lastUpdated_ = snapshot.takenAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm"));
        else
            lastUpdated_ = QStringLiteral("—");
    } else {
        volunteers_ = db_.countManagers();
        totalUsers_ = db_.countUsers();
        lastUpdated_ = QStringLiteral("—");
    }

    lastError_ = db_.meta(QStringLiteral("last_error"));
    const QDateTime success = parseIsoDateTime(db_.meta(QStringLiteral("last_success_at")));
    if (success.isValid()) {
        const qint64 age = success.secsTo(QDateTime::currentDateTimeUtc());
        dataStatus_ = age <= settings_.dataTtlSeconds() ? QStringLiteral("live")
                                                        : QStringLiteral("stale");
        if (lastUpdated_ == QLatin1String("—"))
            lastUpdated_ = success.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm"));
    } else if (!lastError_.isEmpty()) {
        dataStatus_ = QStringLiteral("error");
    } else if (db_.countUsers() > 0) {
        dataStatus_ = QStringLiteral("stale");
    } else {
        dataStatus_ = QStringLiteral("empty");
    }

    emit metricsChanged();
}

int DashboardController::ageFromBirthday(const QString &birthday)
{
    const QDate born = parseIsoDate(birthday);
    if (!born.isValid())
        return -1;
    const QDate today = QDate::currentDate();
    if (born > today)
        return -1;

    int age = today.year() - born.year();
    const QDate birthdayThisYear(today.year(), born.month(),
                                 qMin(born.day(), today.daysInMonth()));
    if (birthdayThisYear.isValid() && birthdayThisYear > today)
        --age;
    return qMax(0, age);
}

QString DashboardController::ageGroupKey(int age)
{
    if (age < 0)
        return QStringLiteral("unknown");
    if (age < 55)
        return QStringLiteral("<55");
    if (age < 65)
        return QStringLiteral("55-64");
    if (age < 75)
        return QStringLiteral("65-74");
    return QStringLiteral("75+");
}

QString DashboardController::referenceLabel(const QHash<qint64, QString> &map, int id)
{
    if (id < 0)
        return QStringLiteral("Не указан");
    return map.value(id, QStringLiteral("Не указан"));
}

void DashboardController::reloadParticipants()
{
    participantRows_.clear();
    outsideProjectMatches_ = 0;
    searchTokens_ = searchWords(search_);

    if (!db_.isOpen()) {
        participants_.setParticipants({});
        emit participantsChanged();
        return;
    }

    QVector<UserRow> rows;
    if (searchAllUsers_) {
        rows = db_.allUsers();
    } else {
        if (selectedIds_.isEmpty()) {
            participants_.setParticipants({});
            emit participantsChanged();
            return;
        }
        rows = db_.selectedUsers(selectedIds_);
    }

    QVector<qint64> userIds;
    userIds.reserve(rows.size());
    for (const UserRow &row : rows)
        userIds.append(row.id);

    const QHash<qint64, QVector<UserTag>> tagMap = db_.tagsForUsers(userIds);
    const QHash<qint64, QStringList> localTagMap = db_.localTagsForUsers(userIds);
    const QHash<qint64, int> noteCounts = db_.noteCounts();
    const QSet<qint64> inWork = db_.inWorkUserIds();

    QSet<qint64> projectTagIds;
    for (qint64 id : tags_.allIds())
        projectTagIds.insert(id);

    struct RankedRow
    {
        ParticipantRow item;
        int score = 0;
    };

    QVector<RankedRow> matched;
    matched.reserve(rows.size());
    for (const UserRow &row : rows) {
        SearchFields fields = buildSearchFields(row, tagMap.value(row.id));
        const QStringList localTags = localTagMap.value(row.id);
        if (!localTags.isEmpty()) {
            const QString localText = normalizeSearchText(localTags.join(QLatin1Char(' ')));
            fields.tags += QLatin1Char(' ') + localText;
            fields.haystack += QLatin1Char(' ') + localText;
        }
        if (!matchesSearch(fields, searchTokens_))
            continue;

        ParticipantRow item;
        item.id = row.id;
        item.createdAt = row.createdAt;
        item.name = row.name.trimmed().isEmpty() ? QStringLiteral("Без имени") : row.name;
        item.city = row.city.trimmed().isEmpty() ? QStringLiteral("Не указан") : row.city;
        item.birthday = row.birthday;
        item.age = ageFromBirthday(row.birthday);
        item.ageGroup = ageGroupKey(item.age);

        if (row.sex == QLatin1String("1"))
            item.sex = QStringLiteral("Мужской");
        else if (row.sex == QLatin1String("2"))
            item.sex = QStringLiteral("Женский");
        else
            item.sex = QStringLiteral("Не указан");

        item.status = referenceLabel(clientStatuses_, row.clientStateId);
        item.advSource = referenceLabel(advSources_, row.advSourceId);
        item.createSource = referenceLabel(createSources_, row.createSourceId);

        QStringList contacts;
        if (!row.phone.trimmed().isEmpty())
            contacts.append(row.phone.trimmed());
        if (!row.email.trimmed().isEmpty())
            contacts.append(row.email.trimmed());
        item.contactText = contacts.join(QStringLiteral(" · "));

        item.isProject = false;
        item.projectActivities = 0;
        item.notesCount = noteCounts.value(row.id, 0);
        item.inWork = inWork.contains(row.id);
        QSet<QString> knownTags;
        for (const UserTag &tag : tagMap.value(row.id)) {
            item.tags.append(tag.name);
            knownTags.insert(tag.name);
            if (projectTagIds.contains(tag.id)) {
                item.isProject = true;
                ++item.projectActivities;
            }
        }
        for (const QString &localTag : localTags) {
            if (!knownTags.contains(localTag))
                item.tags.append(QStringLiteral("• ") + localTag);
        }

        if (!matchesParticipantFilters(item))
            continue;

        matched.append({item, searchScore(fields, searchTokens_)});
    }

    if (!searchAllUsers_ && matched.isEmpty() && !searchTokens_.isEmpty()) {
        const QVector<UserRow> all = db_.allUsers();
        QVector<qint64> allIds;
        allIds.reserve(all.size());
        for (const UserRow &row : all)
            allIds.append(row.id);
        const QHash<qint64, QVector<UserTag>> allTags = db_.tagsForUsers(allIds);

        for (const UserRow &row : all) {
            bool isProject = false;
            for (const UserTag &tag : allTags.value(row.id)) {
                if (projectTagIds.contains(tag.id)) {
                    isProject = true;
                    break;
                }
            }
            if (isProject)
                continue;

            const SearchFields fields = buildSearchFields(row, allTags.value(row.id));
            if (matchesSearch(fields, searchTokens_))
                ++outsideProjectMatches_;
        }
    }

    const QLocale locale{QLocale::Russian};
    QCollator collator{locale};
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);

    const auto isMissing = [](const QString &value) {
        const QString text = value.trimmed();
        return text.isEmpty() || text == QStringLiteral("Не указан")
            || text == QStringLiteral("—");
    };
    const auto compareText = [&collator, &isMissing](const QString &left, const QString &right) {
        const bool leftMissing = isMissing(left);
        const bool rightMissing = isMissing(right);
        if (leftMissing != rightMissing)
            return leftMissing ? 1 : -1;
        return collator.compare(left, right);
    };
    const auto compareInt = [](int left, int right) {
        const bool leftMissing = left < 0;
        const bool rightMissing = right < 0;
        if (leftMissing != rightMissing)
            return leftMissing ? 1 : -1;
        return left < right ? -1 : (left > right ? 1 : 0);
    };
    const auto compareDate = [](const QDateTime &left, const QDateTime &right) {
        if (left.isValid() != right.isValid())
            return left.isValid() ? -1 : 1;
        if (left == right)
            return 0;
        return left < right ? -1 : 1;
    };
    const auto compareBool = [](bool left, bool right) {
        return left == right ? 0 : (left ? 1 : -1);
    };
    const auto isMissingFor = [&](const ParticipantRow &item) {
        if (sortKey_ == QLatin1String("city"))
            return isMissing(item.city);
        if (sortKey_ == QLatin1String("age"))
            return item.age < 0;
        if (sortKey_ == QLatin1String("sex"))
            return isMissing(item.sex);
        if (sortKey_ == QLatin1String("status"))
            return isMissing(item.status);
        if (sortKey_ == QLatin1String("advSource"))
            return isMissing(item.advSource);
        if (sortKey_ == QLatin1String("tags"))
            return item.tags.isEmpty();
        if (sortKey_ == QLatin1String("createdAt"))
            return !item.createdAt.isValid();
        return false;
    };

    std::sort(matched.begin(), matched.end(), [&](const RankedRow &left,
                                                  const RankedRow &right) {
        if (sortKey_ != QLatin1String("relevance")) {
            const bool leftMissing = isMissingFor(left.item);
            const bool rightMissing = isMissingFor(right.item);
            if (leftMissing != rightMissing)
                return !leftMissing;
        }

        int compared = 0;
        if (sortKey_ == QLatin1String("relevance")) {
            if (left.score != right.score)
                compared = left.score < right.score ? 1 : -1;
        } else if (sortKey_ == QLatin1String("name")) {
            compared = compareText(left.item.name, right.item.name);
        } else if (sortKey_ == QLatin1String("city")) {
            compared = compareText(left.item.city, right.item.city);
        } else if (sortKey_ == QLatin1String("age")) {
            compared = compareInt(left.item.age, right.item.age);
        } else if (sortKey_ == QLatin1String("sex")) {
            compared = compareText(left.item.sex, right.item.sex);
        } else if (sortKey_ == QLatin1String("status")) {
            compared = compareText(left.item.status, right.item.status);
        } else if (sortKey_ == QLatin1String("advSource")) {
            compared = compareText(left.item.advSource, right.item.advSource);
        } else if (sortKey_ == QLatin1String("tags")) {
            compared = compareText(left.item.tags.join(QStringLiteral(", ")),
                                   right.item.tags.join(QStringLiteral(", ")));
        } else if (sortKey_ == QLatin1String("notes")) {
            compared = compareInt(left.item.notesCount, right.item.notesCount);
        } else if (sortKey_ == QLatin1String("isProject")) {
            compared = compareBool(left.item.isProject, right.item.isProject);
        } else if (sortKey_ == QLatin1String("inWork")) {
            compared = compareBool(left.item.inWork, right.item.inWork);
        } else if (sortKey_ == QLatin1String("createdAt")) {
            compared = compareDate(left.item.createdAt, right.item.createdAt);
        }

        if (compared == 0)
            compared = compareText(left.item.name, right.item.name);
        if (compared != 0)
            return sortAscending_ ? compared < 0 : compared > 0;
        return left.item.id < right.item.id;
    });

    participantRows_.reserve(matched.size());
    for (const RankedRow &ranked : matched)
        participantRows_.append(ranked.item);

    displayLimit_ = kParticipantPageSize;
    updateParticipantModel();
    emit participantsChanged();
}

void DashboardController::updateParticipantModel()
{
    const int count = qMin(displayLimit_, participantRows_.size());
    participants_.setParticipants(participantRows_.mid(0, count));
}

bool DashboardController::matchesParticipantFilters(const ParticipantRow &row) const
{
    if (filterCity_ != QLatin1String("all") && row.city != filterCity_)
        return false;
    if (filterStatus_ != QLatin1String("all") && row.status != filterStatus_)
        return false;
    if (filterSource_ != QLatin1String("all") && row.advSource != filterSource_)
        return false;

    if (filterSex_ != QLatin1String("all")) {
        if (filterSex_ == QLatin1String("male") && row.sex != QStringLiteral("Мужской"))
            return false;
        if (filterSex_ == QLatin1String("female") && row.sex != QStringLiteral("Женский"))
            return false;
        if (filterSex_ == QLatin1String("unknown") && row.sex != QStringLiteral("Не указан"))
            return false;
    }

    if (filterAge_ != QLatin1String("all")) {
        if (filterAge_ == QLatin1String("unknown")) {
            if (row.age >= 0)
                return false;
        } else {
            if (row.age < 0)
                return false;
            if (filterAge_ == QLatin1String("under18") && row.age >= 18)
                return false;
            if (filterAge_ == QLatin1String("18-24") && (row.age < 18 || row.age > 24))
                return false;
            if (filterAge_ == QLatin1String("25-34") && (row.age < 25 || row.age > 34))
                return false;
            if (filterAge_ == QLatin1String("35-44") && (row.age < 35 || row.age > 44))
                return false;
            if (filterAge_ == QLatin1String("45-54") && (row.age < 45 || row.age > 54))
                return false;
            if (filterAge_ == QLatin1String("55-64") && (row.age < 55 || row.age > 64))
                return false;
            if (filterAge_ == QLatin1String("65+") && row.age < 65)
                return false;
        }
    }

    if (filterContacts_ == QLatin1String("yes") && row.contactText.isEmpty())
        return false;
    if (filterContacts_ == QLatin1String("no") && !row.contactText.isEmpty())
        return false;
    if (filterNotes_ == QLatin1String("yes") && row.notesCount <= 0)
        return false;
    if (filterNotes_ == QLatin1String("no") && row.notesCount > 0)
        return false;
    if (filterWork_ == QLatin1String("yes") && !row.inWork)
        return false;
    if (filterWork_ == QLatin1String("no") && row.inWork)
        return false;

    if (filterCreated_ != QLatin1String("all")) {
        bool ok = false;
        const int days = filterCreated_.toInt(&ok);
        if (!ok || !row.createdAt.isValid())
            return false;
        if (row.createdAt.date() < QDate::currentDate().addDays(-days))
            return false;
    }

    return true;
}

void DashboardController::configureTimers()
{
    refreshTimer_.setInterval(qMax(30, settings_.refreshIntervalSeconds()) * 1000);
    if (!refreshTimer_.isActive())
        refreshTimer_.start();

    statusTimer_.setInterval(60000);
    if (!statusTimer_.isActive())
        statusTimer_.start();
}

void DashboardController::refreshAfterDatabaseChange()
{
    loadReferenceCache();
    loadTagsAndSelection();
    recomputeMetrics();
    reloadParticipants();
}

void DashboardController::clearDataState()
{
    allTags_.clear();
    customIds_.clear();
    selectedIds_.clear();
    participantRows_.clear();
    clientStatuses_.clear();
    advSources_.clear();
    createSources_.clear();
    projectUsers_ = 0;
    volunteers_ = 0;
    totalUsers_ = 0;
    dataStatus_ = QStringLiteral("error");
    lastUpdated_ = QStringLiteral("—");
    tags_.setTags({}, {});
    participants_.setParticipants({});
    emit metricsChanged();
    emit participantsChanged();
}

void DashboardController::setTagSelected(qint64 id, bool selected)
{
    tags_.setSelected(id, selected);
    persistSelection();
    recomputeMetrics();
    reloadParticipants();
    ++dataRevision_;
    emit dataRevisionChanged();
}

void DashboardController::setAllTagsSelected(bool selected)
{
    tags_.setAllSelected(selected);
    persistSelection();
    recomputeMetrics();
    reloadParticipants();
    ++dataRevision_;
    emit dataRevisionChanged();
}

bool DashboardController::addTag(const QString &name)
{
    const QString needle = name.trimmed();
    if (needle.isEmpty()) {
        emit toast(QStringLiteral("Введите название тега."), true);
        return false;
    }

    const TagRow *match = nullptr;
    for (const TagRow &row : allTags_) {
        if (row.name == needle) {
            match = &row;
            break;
        }
    }
    if (!match) {
        const QString folded = needle.toCaseFolded();
        for (const TagRow &row : allTags_) {
            if (row.name.toCaseFolded() == folded) {
                match = &row;
                break;
            }
        }
    }

    if (!match) {
        emit toast(
            QStringLiteral("Тег «%1» не найден среди загруженных тегов CRM. "
                           "Обновите данные и попробуйте снова.")
                .arg(needle),
            true);
        return false;
    }

    const qint64 id = match->id;
    if (matchesProjectTag(match->name) || customIds_.contains(id)) {
        emit toast(QStringLiteral("Тег уже входит в проект."), false);
        return true;
    }

    if (!db_.addCustomTag(id)) {
        emit toast(QStringLiteral("Не удалось добавить тег: %1").arg(db_.lastError()), true);
        return false;
    }

    QVector<qint64> ids = selectedIds_;
    if (!ids.contains(id))
        ids.append(id);
    settings_.setSelectedTagIds(idsToStrings(ids));

    loadTagsAndSelection();
    recomputeMetrics();
    reloadParticipants();
    ++dataRevision_;
    emit dataRevisionChanged();
    emit toast(QStringLiteral("Тег добавлен в проект."), false);
    return true;
}

void DashboardController::removeTag(qint64 id)
{
    if (!customIds_.contains(id)) {
        emit toast(
            QStringLiteral("Этот тег входит в проект по префиксу и не может быть удалён."),
            true);
        return;
    }

    QString name;
    for (const TagRow &row : allTags_) {
        if (row.id == id) {
            name = row.name;
            break;
        }
    }
    if (matchesProjectTag(name)) {
        emit toast(
            QStringLiteral("Этот тег входит в проект по префиксу и не может быть удалён."),
            true);
        return;
    }

    if (!db_.removeCustomTag(id)) {
        emit toast(QStringLiteral("Не удалось удалить тег: %1").arg(db_.lastError()), true);
        return;
    }

    QVector<qint64> ids;
    for (qint64 selectedId : selectedIds_) {
        if (selectedId != id)
            ids.append(selectedId);
    }
    settings_.setSelectedTagIds(idsToStrings(ids));

    loadTagsAndSelection();
    recomputeMetrics();
    reloadParticipants();
    ++dataRevision_;
    emit dataRevisionChanged();
    emit toast(QStringLiteral("Тег удалён из проекта."), false);
}

void DashboardController::setSearch(const QString &search)
{
    if (search_ == search)
        return;
    search_ = search;
    reloadParticipants();
}

void DashboardController::setSearchAllUsers(bool allUsers)
{
    if (searchAllUsers_ == allUsers)
        return;
    settings_.setSearchAllUsers(allUsers);
    applySearchAllUsers(allUsers);
}

void DashboardController::applySearchAllUsers(bool allUsers)
{
    if (searchAllUsers_ == allUsers)
        return;
    searchAllUsers_ = allUsers;
    emit searchScopeChanged();
    reloadParticipants();
}

QVariantMap DashboardController::participantFilters() const
{
    return {
        {QStringLiteral("city"), filterCity_},
        {QStringLiteral("age"), filterAge_},
        {QStringLiteral("sex"), filterSex_},
        {QStringLiteral("status"), filterStatus_},
        {QStringLiteral("source"), filterSource_},
        {QStringLiteral("contacts"), filterContacts_},
        {QStringLiteral("notes"), filterNotes_},
        {QStringLiteral("created"), filterCreated_},
        {QStringLiteral("work"), filterWork_},
    };
}

int DashboardController::activeFilterCount() const
{
    int count = 0;
    const QVariantMap filters = participantFilters();
    for (auto it = filters.cbegin(); it != filters.cend(); ++it) {
        if (it.value().toString() != QLatin1String("all"))
            ++count;
    }
    return count;
}

void DashboardController::setParticipantFilters(const QVariantMap &filters)
{
    const QString city = normalizedFilter(filters, QStringLiteral("city"));
    const QString age = normalizedFilter(filters, QStringLiteral("age"));
    const QString sex = normalizedFilter(filters, QStringLiteral("sex"));
    const QString status = normalizedFilter(filters, QStringLiteral("status"));
    const QString source = normalizedFilter(filters, QStringLiteral("source"));
    const QString contacts = normalizedFilter(filters, QStringLiteral("contacts"));
    const QString notes = normalizedFilter(filters, QStringLiteral("notes"));
    const QString created = normalizedFilter(filters, QStringLiteral("created"));
    const QString work = normalizedFilter(filters, QStringLiteral("work"));

    if (city == filterCity_ && age == filterAge_ && sex == filterSex_
        && status == filterStatus_ && source == filterSource_
        && contacts == filterContacts_ && notes == filterNotes_
        && created == filterCreated_ && work == filterWork_) {
        return;
    }

    filterCity_ = city;
    filterAge_ = age;
    filterSex_ = sex;
    filterStatus_ = status;
    filterSource_ = source;
    filterContacts_ = contacts;
    filterNotes_ = notes;
    filterCreated_ = created;
    filterWork_ = work;
    displayLimit_ = kParticipantPageSize;

    emit filtersChanged();
    reloadParticipants();
}

void DashboardController::applyParticipantView(const QVariantMap &view)
{
    const QString search = view.value(QStringLiteral("search")).toString();
    const bool allUsers = view.value(QStringLiteral("allUsers"), false).toBool();
    const QVariantMap filters = view.value(QStringLiteral("filters")).toMap();
    const QString sortKey = view.value(QStringLiteral("sortKey"),
                                       QStringLiteral("relevance")).toString();
    const bool sortAscending = view.value(QStringLiteral("sortAscending"), true).toBool();

    search_ = search;
    searchAllUsers_ = allUsers;
    settings_.setSearchAllUsers(allUsers);

    filterCity_ = normalizedFilter(filters, QStringLiteral("city"));
    filterAge_ = normalizedFilter(filters, QStringLiteral("age"));
    filterSex_ = normalizedFilter(filters, QStringLiteral("sex"));
    filterStatus_ = normalizedFilter(filters, QStringLiteral("status"));
    filterSource_ = normalizedFilter(filters, QStringLiteral("source"));
    filterContacts_ = normalizedFilter(filters, QStringLiteral("contacts"));
    filterNotes_ = normalizedFilter(filters, QStringLiteral("notes"));
    filterCreated_ = normalizedFilter(filters, QStringLiteral("created"));
    filterWork_ = normalizedFilter(filters, QStringLiteral("work"));

    sortKey_ = sortKey.isEmpty() ? QStringLiteral("relevance") : sortKey;
    sortAscending_ = sortAscending;
    displayLimit_ = kParticipantPageSize;

    emit searchScopeChanged();
    emit filtersChanged();
    emit sortChanged();
    reloadParticipants();
}

QVariantMap DashboardController::filterOptions() const
{
    QVariantMap result;
    QSet<QString> cities;
    QSet<QString> statuses;
    QSet<QString> sources;

    if (db_.isOpen()) {
        const QVector<UserRow> rows = searchAllUsers_
            ? db_.allUsers()
            : db_.selectedUsers(selectedIds_);
        for (const UserRow &row : rows) {
            const QString city = row.city.trimmed();
            cities.insert(city.isEmpty() ? QStringLiteral("Не указан") : city);
            statuses.insert(referenceLabel(clientStatuses_, row.clientStateId));
            sources.insert(referenceLabel(advSources_, row.advSourceId));
        }
    }

    const QLocale locale{QLocale::Russian};
    QCollator collator{locale};
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);

    auto sortedValues = [&collator](QSet<QString> values) {
        QStringList list(values.cbegin(), values.cend());
        std::sort(list.begin(), list.end(), [&collator](const QString &left,
                                                        const QString &right) {
            return collator.compare(left, right) < 0;
        });
        return list;
    };

    result.insert(QStringLiteral("cities"), sortedValues(cities));
    result.insert(QStringLiteral("statuses"), sortedValues(statuses));
    result.insert(QStringLiteral("sources"), sortedValues(sources));
    return result;
}

void DashboardController::setSort(const QString &key, bool ascending)
{
    static const QSet<QString> keys = {
        QStringLiteral("relevance"), QStringLiteral("name"), QStringLiteral("city"),
        QStringLiteral("age"), QStringLiteral("sex"), QStringLiteral("status"),
        QStringLiteral("advSource"), QStringLiteral("tags"), QStringLiteral("notes"),
        QStringLiteral("isProject"), QStringLiteral("inWork"), QStringLiteral("createdAt"),
    };
    const QString normalized = keys.contains(key) ? key : QStringLiteral("relevance");
    if (sortKey_ == normalized && sortAscending_ == ascending)
        return;
    sortKey_ = normalized;
    sortAscending_ = ascending;
    displayLimit_ = kParticipantPageSize;
    emit sortChanged();
    reloadParticipants();
}

void DashboardController::showMoreParticipants()
{
    if (displayLimit_ >= participantRows_.size())
        return;

    const int previous = participants_.rowCount();
    displayLimit_ += kParticipantPageSize;
    const int count = qMin(displayLimit_, participantRows_.size());
    if (count > previous)
        participants_.appendParticipants(participantRows_.mid(previous, count - previous));
    emit participantsChanged();
}

QVariantList DashboardController::participantIds() const
{
    QVariantList result;
    result.reserve(participantRows_.size());
    for (const ParticipantRow &row : participantRows_)
        result.append(row.id);
    return result;
}

void DashboardController::setParticipantsInWork(const QVariantList &ids, bool inWork)
{
    const QVector<qint64> userIds = variantIds(ids);
    if (userIds.isEmpty())
        return;
    if (!db_.setUsersInWork(userIds, inWork)) {
        emit toast(QStringLiteral("Не удалось изменить отметку: %1").arg(db_.lastError()), true);
        return;
    }

    reloadParticipants();
    emit toast(inWork
                   ? QStringLiteral("Отмечено «в работе»: %1").arg(userIds.size())
                   : QStringLiteral("Снята отметка «в работе»: %1").arg(userIds.size()),
               false);
}

bool DashboardController::addLocalTagToParticipants(const QVariantList &ids, qint64 tagId)
{
    const QVector<qint64> userIds = variantIds(ids);
    if (userIds.isEmpty() || tagId <= 0)
        return false;

    QString name;
    for (const TagRow &tag : allTags_) {
        if (tag.id == tagId) {
            name = tag.name;
            break;
        }
    }
    if (name.isEmpty()) {
        emit toast(QStringLiteral("Тег не найден среди загруженных тегов CRM."), true);
        return false;
    }

    if (!db_.addLocalTags(userIds, tagId)) {
        emit toast(QStringLiteral("Не удалось добавить тег: %1").arg(db_.lastError()), true);
        return false;
    }

    reloadParticipants();
    emit toast(QStringLiteral("Тег «%1» добавлен участникам: %2").arg(name).arg(userIds.size()),
               false);
    return true;
}

void DashboardController::exportCsvSelection(const QVariantList &ids, const QUrl &fileUrl)
{
    QSet<qint64> selected;
    for (qint64 id : variantIds(ids))
        selected.insert(id);

    QVector<ParticipantRow> rows;
    rows.reserve(selected.size());
    for (const ParticipantRow &row : participantRows_) {
        if (selected.contains(row.id))
            rows.append(row);
    }

    if (rows.isEmpty()) {
        emit toast(QStringLiteral("Не выбраны участники для экспорта."), true);
        return;
    }
    writeParticipantsCsv(rows, fileUrl);
}

QVariantList DashboardController::quickSearch(const QString &query, int limit) const
{
    QVariantList result;
    const QStringList tokens = searchWords(query);
    if (tokens.isEmpty() || !db_.isOpen())
        return result;

    const QVector<UserRow> rows = db_.allUsers();
    QVector<qint64> userIds;
    userIds.reserve(rows.size());
    for (const UserRow &row : rows)
        userIds.append(row.id);

    const QHash<qint64, QVector<UserTag>> tagMap = db_.tagsForUsers(userIds);
    const QHash<qint64, QStringList> localTagMap = db_.localTagsForUsers(userIds);
    const QHash<qint64, int> noteCounts = db_.noteCounts();
    const QSet<qint64> inWork = db_.inWorkUserIds();
    const QVector<qint64> projectTagIds = tags_.allIds();

    struct Match
    {
        UserRow row;
        QVector<UserTag> tags;
        QStringList localTags;
        int score = 0;
        bool isProject = false;
    };

    QVector<Match> matches;
    for (const UserRow &row : rows) {
        const QVector<UserTag> userTags = tagMap.value(row.id);
        const QStringList localTags = localTagMap.value(row.id);
        SearchFields fields = buildSearchFields(row, userTags);
        if (!localTags.isEmpty()) {
            const QString localText = normalizeSearchText(localTags.join(QLatin1Char(' ')));
            fields.tags += QLatin1Char(' ') + localText;
            fields.haystack += QLatin1Char(' ') + localText;
        }
        if (!matchesSearch(fields, tokens))
            continue;

        Match match;
        match.row = row;
        match.tags = userTags;
        match.localTags = localTags;
        match.score = searchScore(fields, tokens);
        for (const UserTag &tag : userTags) {
            if (projectTagIds.contains(tag.id)) {
                match.isProject = true;
                break;
            }
        }
        matches.append(match);
    }

    const QLocale locale{QLocale::Russian};
    QCollator collator{locale};
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::sort(matches.begin(), matches.end(), [&collator](const Match &left, const Match &right) {
        if (left.score != right.score)
            return left.score > right.score;
        if (left.isProject != right.isProject)
            return left.isProject;
        const int compared = collator.compare(left.row.name, right.row.name);
        if (compared != 0)
            return compared < 0;
        return left.row.id < right.row.id;
    });

    const int count = qBound(0, limit, 20);
    result.reserve(qMin(count, matches.size()));
    for (int i = 0; i < matches.size() && i < count; ++i) {
        const Match &match = matches.at(i);
        QStringList tags;
        QSet<QString> knownTags;
        tags.reserve(match.tags.size() + match.localTags.size());
        for (const UserTag &tag : match.tags) {
            tags.append(tag.name);
            knownTags.insert(tag.name);
        }
        for (const QString &tag : match.localTags) {
            if (!knownTags.contains(tag))
                tags.append(QStringLiteral("• ") + tag);
        }

        QStringList contacts;
        if (!match.row.phone.trimmed().isEmpty())
            contacts.append(match.row.phone.trimmed());
        if (!match.row.email.trimmed().isEmpty())
            contacts.append(match.row.email.trimmed());

        QVariantMap item;
        item.insert(QStringLiteral("id"), match.row.id);
        item.insert(QStringLiteral("name"),
                    match.row.name.trimmed().isEmpty() ? QStringLiteral("Без имени")
                                                       : match.row.name.trimmed());
        item.insert(QStringLiteral("city"), match.row.city.trimmed());
        item.insert(QStringLiteral("contacts"), contacts.join(QStringLiteral(" · ")));
        item.insert(QStringLiteral("tags"), tags.join(QStringLiteral(", ")));
        item.insert(QStringLiteral("isProject"), match.isProject);
        item.insert(QStringLiteral("inWork"), inWork.contains(match.row.id));
        item.insert(QStringLiteral("notesCount"), noteCounts.value(match.row.id, 0));
        result.append(item);
    }
    return result;
}

QString DashboardController::highlight(const QString &text, const QColor &color) const
{
    if (text.isEmpty())
        return {};
    if (searchTokens_.isEmpty())
        return text.toHtmlEscaped();

    QString normalized;
    normalized.reserve(text.size());
    QVector<int> sourceIndex;
    sourceIndex.reserve(text.size());

    for (int i = 0; i < text.size(); ++i) {
        const QString folded = QString(text.at(i)).toCaseFolded();
        for (QChar character : folded) {
            if (character == QChar(0x0451))
                character = QChar(0x0435);
            normalized.append(character);
            sourceIndex.append(i);
        }
    }

    QVector<bool> marked(text.size(), false);
    for (const QString &token : searchTokens_) {
        if (token.size() < 2)
            continue;
        int position = 0;
        while ((position = normalized.indexOf(token, position)) >= 0) {
            const int first = sourceIndex.value(position, 0);
            const int last = sourceIndex.value(position + token.size() - 1, first);
            for (int i = first; i <= last && i < marked.size(); ++i)
                marked[i] = true;
            position += token.size();
        }
    }

    bool hasMarks = false;
    for (bool value : marked) {
        if (value) {
            hasMarks = true;
            break;
        }
    }
    if (!hasMarks)
        return text.toHtmlEscaped();

    const QString background = color.isValid() ? color.name(QColor::HexRgb)
                                               : QStringLiteral("#5f86bb");
    QString html;
    QString segment;
    bool segmentMarked = marked.first();

    auto flush = [&html, &segment, &segmentMarked, &background]() {
        if (segment.isEmpty())
            return;
        if (segmentMarked) {
            html += QStringLiteral("<span style=\"background-color:%1;\">%2</span>")
                        .arg(background, segment.toHtmlEscaped());
        } else {
            html += segment.toHtmlEscaped();
        }
        segment.clear();
    };

    for (int i = 0; i < text.size(); ++i) {
        if (marked.at(i) != segmentMarked) {
            flush();
            segmentMarked = marked.at(i);
        }
        segment.append(text.at(i));
    }
    flush();
    return html;
}

QVariantMap DashboardController::participantDetail(qint64 userId) const
{
    const UserRow row = db_.userById(userId);
    if (row.id <= 0)
        return {};

    QVector<qint64> ids;
    ids.append(userId);
    const QVector<UserTag> userTags = db_.tagsForUsers(ids).value(userId);
    const QStringList localTags = db_.localTagsForUsers(ids).value(userId);

    QSet<qint64> projectTagIds;
    for (qint64 id : tags_.allIds())
        projectTagIds.insert(id);

    QVariantList tags;
    QSet<QString> knownTags;
    int projectActivities = 0;
    bool isProject = false;
    for (const UserTag &tag : userTags) {
        const bool project = projectTagIds.contains(tag.id);
        QVariantMap tagMap;
        tagMap.insert(QStringLiteral("id"), tag.id);
        tagMap.insert(QStringLiteral("name"), tag.name);
        tagMap.insert(QStringLiteral("project"), project);
        tagMap.insert(QStringLiteral("local"), false);
        tags.append(tagMap);
        knownTags.insert(tag.name);
        if (project) {
            isProject = true;
            ++projectActivities;
        }
    }
    for (const QString &localTag : localTags) {
        if (knownTags.contains(localTag))
            continue;
        QVariantMap tagMap;
        tagMap.insert(QStringLiteral("id"), 0);
        tagMap.insert(QStringLiteral("name"), QStringLiteral("• ") + localTag);
        tagMap.insert(QStringLiteral("project"), false);
        tagMap.insert(QStringLiteral("local"), true);
        tags.append(tagMap);
    }

    const int age = ageFromBirthday(row.birthday);
    QString sex = QStringLiteral("Не указан");
    if (row.sex == QLatin1String("1"))
        sex = QStringLiteral("Мужской");
    else if (row.sex == QLatin1String("2"))
        sex = QStringLiteral("Женский");

    QStringList contacts;
    if (!row.phone.trimmed().isEmpty())
        contacts.append(row.phone.trimmed());
    if (!row.email.trimmed().isEmpty())
        contacts.append(row.email.trimmed());

    QVariantMap detail;
    detail.insert(QStringLiteral("id"), row.id);
    detail.insert(QStringLiteral("name"),
                  row.name.trimmed().isEmpty() ? QStringLiteral("Без имени") : row.name);
    detail.insert(QStringLiteral("phone"), row.phone);
    detail.insert(QStringLiteral("email"), row.email);
    detail.insert(QStringLiteral("contactText"), contacts.join(QStringLiteral(" · ")));
    detail.insert(QStringLiteral("city"),
                  row.city.trimmed().isEmpty() ? QStringLiteral("Не указан") : row.city);
    const QDate birthday = parseIsoDate(row.birthday);
    detail.insert(QStringLiteral("birthday"),
                  birthday.isValid() ? birthday.toString(Qt::ISODate) : QString());
    detail.insert(QStringLiteral("age"), age);
    detail.insert(QStringLiteral("ageGroup"), ageGroupKey(age));
    detail.insert(QStringLiteral("sex"), sex);
    detail.insert(QStringLiteral("sexId"), row.sex);
    detail.insert(QStringLiteral("status"), referenceLabel(clientStatuses_, row.clientStateId));
    detail.insert(QStringLiteral("clientStateId"), row.clientStateId);
    detail.insert(QStringLiteral("advSource"), referenceLabel(advSources_, row.advSourceId));
    detail.insert(QStringLiteral("advSourceId"), row.advSourceId);
    detail.insert(QStringLiteral("createSource"),
                  referenceLabel(createSources_, row.createSourceId));
    detail.insert(QStringLiteral("createdAt"),
                  row.createdAt.isValid()
                      ? row.createdAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm"))
                      : QStringLiteral("—"));
    detail.insert(QStringLiteral("updatedAt"),
                  row.updatedAt.isValid()
                      ? row.updatedAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm"))
                      : QStringLiteral("—"));
    detail.insert(QStringLiteral("tags"), tags);
    detail.insert(QStringLiteral("isProject"), isProject);
    detail.insert(QStringLiteral("inWork"), db_.inWorkUserIds().contains(userId));
    detail.insert(QStringLiteral("projectActivities"), projectActivities);

    const QVariantMap storedDetails = db_.userDetails(userId);
    QVariantList attributes;
    const QVariantList storedAttributes = storedDetails.value(QStringLiteral("attributes")).toList();
    for (const QVariant &value : storedAttributes) {
        const QVariantMap attribute = value.toMap();
        const QString alias = attribute.value(QStringLiteral("alias")).toString();
        if (alias == QLatin1String("city") || alias == QLatin1String("birthday")
            || alias == QLatin1String("sex")) {
            continue;
        }

        QString display = attribute.value(QStringLiteral("value")).toString();
        const QString attributeType = attribute.value(QStringLiteral("type")).toString();
        if (attributeType == QLatin1String("boolean")) {
            display = display == QLatin1String("1") || display == QLatin1String("true")
                ? QStringLiteral("Да") : (display.isEmpty() ? QString() : QStringLiteral("Нет"));
        }
        const QVariantList selected = attribute.value(QStringLiteral("values")).toList();
        if (!selected.isEmpty()) {
            QStringList names;
            for (const QVariant &selectedValue : selected) {
                const QString name = selectedValue.toMap().value(QStringLiteral("name")).toString();
                if (!name.isEmpty())
                    names.append(name);
            }
            display = names.join(QStringLiteral(", "));
        }
        if (display.isEmpty())
            display = QStringLiteral("—");

        QString attributeName = attribute.value(QStringLiteral("name")).toString();
        if (attributeName.isEmpty())
            attributeName = alias;
        QVariantMap item;
        item.insert(QStringLiteral("id"), attribute.value(QStringLiteral("id")));
        item.insert(QStringLiteral("alias"), alias);
        item.insert(QStringLiteral("name"), attributeName);
        item.insert(QStringLiteral("type"), attributeType);
        item.insert(QStringLiteral("value"), display);
        attributes.append(item);
    }
    detail.insert(QStringLiteral("attributes"), attributes);

    const QHash<qint64, QString> filialNames = db_.referenceMap(QStringLiteral("filials"));
    QVariantList filials;
    const QVariantList storedFilials = storedDetails.value(QStringLiteral("filials")).toList();
    for (const QVariant &value : storedFilials) {
        const qint64 id = value.toLongLong();
        if (id <= 0)
            continue;
        QVariantMap filial;
        filial.insert(QStringLiteral("id"), id);
        filial.insert(QStringLiteral("name"),
                      filialNames.value(id, QStringLiteral("Филиал #%1").arg(id)));
        filials.append(filial);
    }
    detail.insert(QStringLiteral("filials"), filials);

    const QVariantMap storedLinks = storedDetails.value(QStringLiteral("links")).toMap();
    QVariantList links;
    auto addLink = [&links](const QString &label, const QString &value) {
        if (value.trimmed().isEmpty())
            return;
        QVariantMap link;
        link.insert(QStringLiteral("label"), label);
        link.insert(QStringLiteral("value"), value);
        links.append(link);
    };
    const int amoId = storedLinks.value(QStringLiteral("amoCRMContactId")).toInt();
    if (amoId > 0)
        addLink(QStringLiteral("amoCRM"), QStringLiteral("Контакт #%1").arg(amoId));
    const int bitrixId = storedLinks.value(QStringLiteral("bitrixContactId")).toInt();
    if (bitrixId > 0)
        addLink(QStringLiteral("Битрикс24"), QStringLiteral("Контакт #%1").arg(bitrixId));
    const int vkId = storedLinks.value(QStringLiteral("vkAdsBannerId")).toInt();
    if (vkId > 0)
        addLink(QStringLiteral("VK Реклама"), QStringLiteral("Объявление #%1").arg(vkId));
    const QVariantList telegram = storedLinks.value(QStringLiteral("telegramAccounts")).toList();
    for (const QVariant &value : telegram) {
        const QVariantMap account = value.toMap();
        const QString username = account.value(QStringLiteral("username")).toString();
        const QString phone = account.value(QStringLiteral("phone")).toString();
        addLink(QStringLiteral("Telegram"),
                username.isEmpty() ? phone : QStringLiteral("@%1").arg(username));
    }
    const QVariantList wazzup = storedLinks.value(QStringLiteral("wazzupAssigns")).toList();
    for (const QVariant &value : wazzup) {
        const QVariantMap assign = value.toMap();
        const QString channel = assign.value(QStringLiteral("channelId")).toString();
        const QString chatType = assign.value(QStringLiteral("chatType")).toString();
        QString text = channel;
        if (!chatType.isEmpty())
            text += QStringLiteral(" · %1").arg(chatType);
        const qint64 chatId = assign.value(QStringLiteral("chatId")).toLongLong();
        if (chatId > 0)
            text += QStringLiteral(" · чат #%1").arg(chatId);
        addLink(QStringLiteral("Wazzup"), text);
    }
    detail.insert(QStringLiteral("links"), links);

    const QVector<NoteRow> noteRows = db_.notesForUser(userId);
    QVariantList notes;
    notes.reserve(noteRows.size());
    for (const NoteRow &note : noteRows) {
        QVariantMap noteMap;
        noteMap.insert(QStringLiteral("id"), note.id);
        noteMap.insert(QStringLiteral("body"), note.body);
        noteMap.insert(QStringLiteral("author"), note.author);
        noteMap.insert(QStringLiteral("createdLabel"),
                       note.createdAt.isValid()
                           ? note.createdAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy, HH:mm"))
                           : QStringLiteral("—"));
        noteMap.insert(QStringLiteral("edited"),
                       note.updatedAt.isValid() && note.createdAt.isValid()
                           && note.createdAt.secsTo(note.updatedAt) > 1);
        notes.append(noteMap);
    }
    detail.insert(QStringLiteral("notes"), notes);
    detail.insert(QStringLiteral("notesCount"), notes.size());
    return detail;
}

QVariantList DashboardController::referenceOptions(const QString &kind) const
{
    const QHash<qint64, QString> *map = nullptr;
    if (kind == QLatin1String("status"))
        map = &clientStatuses_;
    else if (kind == QLatin1String("source"))
        map = &advSources_;
    if (!map)
        return {};

    QVector<QPair<qint64, QString>> rows;
    rows.reserve(map->size());
    for (auto it = map->cbegin(); it != map->cend(); ++it)
        rows.append({it.key(), it.value()});

    const QLocale locale{QLocale::Russian};
    QCollator collator{locale};
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(rows.begin(), rows.end(), [&collator](const auto &left, const auto &right) {
        return collator.compare(left.second, right.second) < 0;
    });

    QVariantList result;
    result.reserve(rows.size());
    for (const auto &row : rows) {
        QVariantMap option;
        option.insert(QStringLiteral("value"), row.first);
        option.insert(QStringLiteral("label"), row.second);
        result.append(option);
    }
    return result;
}

QVariantList DashboardController::crmTags() const
{
    QVariantList result;
    result.reserve(allTags_.size());
    for (const TagRow &tag : allTags_) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), tag.id);
        item.insert(QStringLiteral("name"), tag.name);
        item.insert(QStringLiteral("project"),
                    matchesProjectTag(tag.name) || customIds_.contains(tag.id));
        result.append(item);
    }
    return result;
}

void DashboardController::loadParticipantComments(qint64 userId)
{
    if (userId <= 0)
        return;
    if (!apiKeyConfigured()) {
        emit participantCommentsLoaded(
            userId, {},
            QStringLiteral("Для загрузки комментариев нужен API-ключ CRM."));
        return;
    }

    commentsUserId_ = userId;
    const SyncConfig config = settings_.syncConfig();
    commentsWatcher_.setFuture(QtConcurrent::run([config, userId]() {
        CrmClient client(config);
        UserCommentsResult result;
        QString error;
        result.ok = client.fetchUserComments(userId, &result.comments, &error);
        result.error = error;
        return result;
    }));
}

void DashboardController::addParticipantComment(qint64 userId, const QString &body,
                                                bool showToUser)
{
    startCommentMutation(QStringLiteral("create"), 0, userId, body, showToUser);
}

void DashboardController::updateParticipantComment(qint64 commentId, qint64 userId,
                                                   const QString &body, bool showToUser)
{
    startCommentMutation(QStringLiteral("update"), commentId, userId, body, showToUser);
}

void DashboardController::deleteParticipantComment(qint64 commentId, qint64 userId)
{
    startCommentMutation(QStringLiteral("delete"), commentId, userId, {}, true);
}

void DashboardController::startCommentMutation(const QString &operation, qint64 commentId,
                                               qint64 userId, const QString &body,
                                               bool showToUser)
{
    const QString text = body.trimmed();
    if (userId <= 0 || (operation != QLatin1String("delete") && text.isEmpty())) {
        const QString error = QStringLiteral("Текст комментария не может быть пустым.");
        emit toast(error, true);
        emit participantCommentMutationFinished(false, error, userId, 0);
        return;
    }
    if (text.length() > 1000) {
        const QString error = QStringLiteral("Комментарий слишком длинный (максимум 1000 символов).");
        emit toast(error, true);
        emit participantCommentMutationFinished(false, error, userId, 0);
        return;
    }
    if (commentMutationBusy_) {
        const QString error = QStringLiteral("Дождитесь завершения предыдущей операции.");
        emit toast(error, true);
        emit participantCommentMutationFinished(false, error, userId, 0);
        return;
    }
    if (!apiKeyConfigured()) {
        const QString error = QStringLiteral("Сначала укажите API-ключ CRM в настройках.");
        emit toast(error, true);
        emit participantCommentMutationFinished(false, error, userId, 0);
        return;
    }

    commentMutationBusy_ = true;
    commentMutationOperation_ = operation;
    commentMutationCommentId_ = commentId;
    commentMutationUserId_ = userId;
    commentMutationBody_ = text;
    commentMutationShowToUser_ = showToUser;
    emit commentStateChanged();

    const SyncConfig config = settings_.syncConfig();
    commentMutationWatcher_.setFuture(QtConcurrent::run(
        [config, operation, commentId, userId, text, showToUser]() {
            CrmClient client(config);
            UserCommentMutationResult result;
            QString error;
            UserCommentRow comment;
            if (operation == QLatin1String("create")) {
                result.ok = client.createUserComment(userId, text, showToUser, &comment, &error);
            } else if (operation == QLatin1String("update")) {
                result.ok = client.updateUserComment(commentId, text, showToUser, &comment, &error);
            } else if (operation == QLatin1String("delete")) {
                result.ok = client.deleteUserComment(commentId, &error);
            }
            result.comment = comment;
            result.error = error;
            return result;
        }));
}

void DashboardController::handleCommentMutation()
{
    const UserCommentMutationResult result = commentMutationWatcher_.result();
    const QString operation = commentMutationOperation_;
    const qint64 userId = commentMutationUserId_;
    commentMutationBusy_ = false;
    commentMutationOperation_.clear();
    commentMutationCommentId_ = 0;
    commentMutationUserId_ = 0;
    commentMutationBody_.clear();
    commentMutationShowToUser_ = true;
    emit commentStateChanged();

    if (!result.ok) {
        emit toast(QStringLiteral("Не удалось сохранить комментарий: %1").arg(result.error), true);
        emit participantCommentMutationFinished(false, result.error, userId, 0);
        return;
    }

    if (operation == QLatin1String("create"))
        emit toast(QStringLiteral("Комментарий добавлен в CRM."), false);
    else if (operation == QLatin1String("update"))
        emit toast(QStringLiteral("Комментарий обновлён в CRM."), false);
    else
        emit toast(QStringLiteral("Комментарий удалён из CRM."), false);

    const qint64 commentId =
        (operation == QLatin1String("create") || operation == QLatin1String("update"))
            ? result.comment.id : 0;
    emit participantCommentMutationFinished(true, QString(), userId, commentId);
    loadParticipantComments(userId);
}

void DashboardController::createParticipant(const QVariantMap &values)
{
    const UserWriteData data = writeDataFromMap(values);
    if (data.name.isEmpty()) {
        const QString error = QStringLiteral("Укажите ФИО участника.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, 0, QStringLiteral("create"));
        return;
    }
    if (!data.birthday.isEmpty() && !parseIsoDate(data.birthday).isValid()) {
        const QString error = QStringLiteral("Дата рождения должна быть в формате ГГГГ-ММ-ДД.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, 0, QStringLiteral("create"));
        return;
    }
    startParticipantMutation(QStringLiteral("create"), data);
}

void DashboardController::updateParticipant(qint64 userId, const QVariantMap &values)
{
    if (userId <= 0)
        return;

    UserWriteData data = writeDataFromMap(values);
    data.id = userId;
    if (data.fields.isEmpty()) {
        const QString error = QStringLiteral("Не переданы поля для обновления участника.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, userId, QStringLiteral("update"));
        return;
    }
    if (data.hasField(QStringLiteral("name")) && data.name.isEmpty()) {
        const QString error = QStringLiteral("ФИО участника не может быть пустым.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, userId, QStringLiteral("update"));
        return;
    }
    if (data.hasField(QStringLiteral("birthday")) && !data.birthday.isEmpty()
        && !parseIsoDate(data.birthday).isValid()) {
        const QString error = QStringLiteral("Дата рождения должна быть в формате ГГГГ-ММ-ДД.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, userId, QStringLiteral("update"));
        return;
    }
    startParticipantMutation(QStringLiteral("update"), data);
}

void DashboardController::deleteParticipant(qint64 userId)
{
    if (userId <= 0)
        return;
    UserWriteData data;
    data.id = userId;
    startParticipantMutation(QStringLiteral("delete"), data);
}

void DashboardController::setParticipantCrmTags(qint64 userId,
                                                 const QVariantList &tagIds)
{
    if (userId <= 0)
        return;

    QSet<qint64> known;
    for (const TagRow &tag : allTags_)
        known.insert(tag.id);

    QVector<qint64> tags;
    QSet<qint64> seen;
    for (qint64 id : variantIds(tagIds)) {
        if (known.contains(id) && !seen.contains(id)) {
            seen.insert(id);
            tags.append(id);
        }
    }

    UserWriteData data;
    data.id = userId;
    startParticipantMutation(QStringLiteral("tags"), data, tags);
}

void DashboardController::startParticipantMutation(const QString &operation,
                                                    const UserWriteData &data,
                                                    const QVector<qint64> &tagIds)
{
    if (participantMutationBusy_) {
        const QString error = QStringLiteral("Дождитесь завершения предыдущей операции.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, data.id, operation);
        return;
    }
    if (!apiKeyConfigured()) {
        const QString error = QStringLiteral("Сначала укажите API-ключ CRM в настройках.");
        emit toast(error, true);
        emit participantMutationFinished(false, error, data.id, operation);
        return;
    }

    participantMutationBusy_ = true;
    participantMutationOperation_ = operation;
    participantMutationId_ = data.id;
    participantMutationData_ = data;
    participantMutationTagIds_ = tagIds;
    emit participantMutationBusyChanged();

    const SyncConfig config = settings_.syncConfig();
    participantWatcher_.setFuture(QtConcurrent::run([config, operation, data, tagIds]() {
        CrmClient client(config);
        UserMutationResult result;
        QString error;
        if (operation == QLatin1String("create")) {
            UserRow created;
            result.ok = client.createUser(data, &created, &error);
            result.user = created;
        } else if (operation == QLatin1String("update")) {
            result.ok = client.updateUser(data.id, data, &error);
        } else if (operation == QLatin1String("delete")) {
            result.ok = client.deleteUser(data.id, &error);
        } else if (operation == QLatin1String("tags")) {
            result.ok = client.setUserTags(data.id, tagIds, &error);
        }
        result.error = error;
        return result;
    }));
}

void DashboardController::handleParticipantMutation()
{
    const UserMutationResult result = participantWatcher_.result();
    const QString operation = participantMutationOperation_;
    const QVector<qint64> tagIds = participantMutationTagIds_;
    qint64 userId = participantMutationId_;

    participantMutationBusy_ = false;
    participantMutationOperation_.clear();
    participantMutationId_ = 0;
    participantMutationTagIds_.clear();
    emit participantMutationBusyChanged();

    if (!result.ok) {
        emit toast(QStringLiteral("Не удалось сохранить изменения: %1").arg(result.error), true);
        emit participantMutationFinished(false, result.error, userId, operation);
        return;
    }

    if (operation == QLatin1String("tags")) {
        bool isProject = false;
        for (const TagRow &tag : allTags_) {
            if (!tagIds.contains(tag.id))
                continue;
            if (matchesProjectTag(tag.name) || customIds_.contains(tag.id)) {
                isProject = true;
                break;
            }
        }
        if (!db_.setUserTags(userId, tagIds, isProject)) {
            const QString error = QStringLiteral("Не удалось обновить теги: %1")
                                      .arg(db_.lastError());
            emit toast(error, true);
            emit participantMutationFinished(false, error, userId, operation);
            return;
        }

        refreshAfterDatabaseChange();
        ++dataRevision_;
        emit dataRevisionChanged();
        emit toast(QStringLiteral("Теги участника обновлены."), false);
        emit participantMutationFinished(true, QString(), userId, operation);
        return;
    }

    if (operation == QLatin1String("delete")) {
        if (!db_.deleteUser(userId)) {
            const QString error = QStringLiteral("Не удалось удалить участника из локальной базы: %1")
                                      .arg(db_.lastError());
            emit toast(error, true);
            emit participantMutationFinished(false, error, userId, operation);
            return;
        }
    } else {
        UserRow user;
        if (operation == QLatin1String("create")) {
            user = result.user;
            if (user.id <= 0) {
                const QString error = QStringLiteral("CRM не вернула данные созданного участника.");
                emit toast(error, true);
                emit participantMutationFinished(false, error, userId, operation);
                return;
            }
            userId = user.id;
        } else {
            user = db_.userById(userId);
            if (user.id <= 0) {
                const QString error = QStringLiteral("Участник не найден в локальной базе.");
                emit toast(error, true);
                emit participantMutationFinished(false, error, userId, operation);
                return;
            }
            user.tags = db_.tagsForUsers({userId}).value(userId);
            const QVariantMap details = db_.userDetails(userId);
            user.attributes = details.value(QStringLiteral("attributes")).toList();
            const QVariantList storedFilials = details.value(QStringLiteral("filials")).toList();
            for (const QVariant &filial : storedFilials)
                user.filialIds.append(filial.toLongLong());
            user.links = details.value(QStringLiteral("links")).toMap();
            const UserWriteData &data = participantMutationData_;
            if (data.hasField(QStringLiteral("name")))
                user.name = data.name;
            if (data.hasField(QStringLiteral("phone")))
                user.phone = data.phone;
            if (data.hasField(QStringLiteral("email")))
                user.email = data.email;
            if (data.hasField(QStringLiteral("city")))
                user.city = data.city;
            if (data.hasField(QStringLiteral("birthday")))
                user.birthday = data.birthday;
            if (data.hasField(QStringLiteral("sex")))
                user.sex = data.sex;
            if (data.hasField(QStringLiteral("clientStateId")) && data.clientStateId > 0)
                user.clientStateId = data.clientStateId;
            if (data.hasField(QStringLiteral("advSourceId")) && data.advSourceId > 0)
                user.advSourceId = data.advSourceId;
            user.updatedAt = QDateTime::currentDateTimeUtc();
        }

        bool isProject = false;
        for (const UserTag &tag : user.tags) {
            if (customIds_.contains(tag.id) || matchesProjectTag(tag.name)) {
                isProject = true;
                break;
            }
        }
        QSet<qint64> projectIds;
        if (isProject)
            projectIds.insert(user.id);

        if (!db_.upsertUsers({user}, projectIds)) {
            const QString error = QStringLiteral("Не удалось обновить локальную базу: %1")
                                      .arg(db_.lastError());
            emit toast(error, true);
            emit participantMutationFinished(false, error, userId, operation);
            return;
        }
    }

    refreshAfterDatabaseChange();
    ++dataRevision_;
    emit dataRevisionChanged();

    if (operation == QLatin1String("create"))
        emit toast(QStringLiteral("Участник добавлен."), false);
    else if (operation == QLatin1String("update"))
        emit toast(QStringLiteral("Данные участника сохранены."), false);
    else
        emit toast(QStringLiteral("Участник удалён."), false);

    emit participantMutationFinished(true, QString(), userId, operation);
}

bool DashboardController::addParticipantNote(qint64 userId, const QString &body)
{
    return addParticipantNoteReturningId(userId, body) > 0;
}

qint64 DashboardController::addParticipantNoteReturningId(qint64 userId, const QString &body)
{
    if (db_.userById(userId).id <= 0) {
        emit toast(QStringLiteral("Участник не найден."), true);
        return 0;
    }

    const QString text = body.trimmed();
    if (text.isEmpty()) {
        emit toast(QStringLiteral("Текст заметки не может быть пустым."), true);
        return 0;
    }
    if (text.size() > 5000) {
        emit toast(QStringLiteral("Заметка слишком длинная (максимум 5000 символов)."), true);
        return 0;
    }

    NoteRow created;
    if (!db_.addNote(userId, QStringLiteral("Куратор"), text, &created)) {
        emit toast(QStringLiteral("Не удалось сохранить заметку: %1").arg(db_.lastError()), true);
        return 0;
    }

    updateNoteCount(userId);
    emit toast(QStringLiteral("Заметка добавлена."), false);
    return created.id;
}

bool DashboardController::updateParticipantNote(qint64 noteId, const QString &body)
{
    const NoteRow note = db_.noteById(noteId);
    if (note.id <= 0) {
        emit toast(QStringLiteral("Заметка не найдена."), true);
        return false;
    }

    const QString text = body.trimmed();
    if (text.isEmpty()) {
        emit toast(QStringLiteral("Текст заметки не может быть пустым."), true);
        return false;
    }
    if (text.size() > 5000) {
        emit toast(QStringLiteral("Заметка слишком длинная (максимум 5000 символов)."), true);
        return false;
    }

    if (!db_.updateNote(noteId, text)) {
        emit toast(QStringLiteral("Не удалось обновить заметку: %1").arg(db_.lastError()), true);
        return false;
    }

    updateNoteCount(note.userId);
    emit toast(QStringLiteral("Заметка обновлена."), false);
    return true;
}

bool DashboardController::deleteParticipantNote(qint64 noteId)
{
    const NoteRow note = db_.noteById(noteId);
    if (note.id <= 0) {
        emit toast(QStringLiteral("Заметка не найдена."), true);
        return false;
    }

    if (!db_.deleteNote(noteId)) {
        emit toast(QStringLiteral("Не удалось удалить заметку: %1").arg(db_.lastError()), true);
        return false;
    }

    updateNoteCount(note.userId);
    emit toast(QStringLiteral("Заметка удалена."), false);
    return true;
}

bool DashboardController::restoreParticipantNote(qint64 userId, const QString &author,
                                                  const QString &body)
{
    const QString text = body.trimmed();
    if (text.isEmpty())
        return false;

    NoteRow created;
    if (!db_.addNote(userId, author, text, &created)) {
        emit toast(QStringLiteral("Не удалось восстановить заметку: %1").arg(db_.lastError()), true);
        return false;
    }

    updateNoteCount(userId);
    emit toast(QStringLiteral("Заметка восстановлена."), false);
    return true;
}

void DashboardController::updateNoteCount(qint64 userId)
{
    const int count = db_.notesForUser(userId).size();
    for (ParticipantRow &row : participantRows_) {
        if (row.id == userId) {
            row.notesCount = count;
            break;
        }
    }
    participants_.setNoteCount(userId, count);
}

void DashboardController::exportCsv(const QUrl &fileUrl)
{
    if (participantRows_.isEmpty()) {
        emit toast(QStringLiteral("Нет данных для экспорта."), true);
        return;
    }
    writeParticipantsCsv(participantRows_, fileUrl);
}

bool DashboardController::writeParticipantsCsv(const QVector<ParticipantRow> &rows,
                                                const QUrl &fileUrl)
{
    if (rows.isEmpty()) {
        emit toast(QStringLiteral("Нет данных для экспорта."), true);
        return false;
    }
    if (!fileUrl.isLocalFile()) {
        emit toast(QStringLiteral("Не удалось определить путь для сохранения файла."), true);
        return false;
    }

    QFile file(fileUrl.toLocalFile());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit toast(QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()), true);
        return false;
    }

    QStringList lines;
    lines.append(QStringLiteral(
        "ID;ФИО;В работе;В проекте;Город;Возраст;Возрастная группа;Пол;Статус клиента;"
        "Источник;Способ заведения;Активности;Теги"));

    for (const ParticipantRow &row : rows) {
        QStringList cells;
        cells << QString::number(row.id);
        cells << csvCell(row.name);
        cells << (row.inWork ? QStringLiteral("Да") : QStringLiteral("Нет"));
        cells << (row.isProject ? QStringLiteral("Да") : QStringLiteral("Нет"));
        cells << csvCell(row.city);
        cells << (row.age >= 0 ? QString::number(row.age) : QString());
        cells << csvCell(row.ageGroup);
        cells << csvCell(row.sex);
        cells << csvCell(row.status);
        cells << csvCell(row.advSource);
        cells << csvCell(row.createSource);
        cells << QString::number(row.projectActivities);
        cells << csvCell(row.tags.join(QStringLiteral(", ")));
        lines.append(cells.join(QLatin1Char(';')));
    }

    const QByteArray payload = QByteArrayLiteral("\xEF\xBB\xBF")
        + (lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n")).toUtf8();
    if (file.write(payload) < 0) {
        emit toast(QStringLiteral("Не удалось записать файл: %1").arg(file.errorString()), true);
        return false;
    }
    file.close();
#ifdef Q_OS_UNIX
    QFile::setPermissions(file.fileName(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    emit toast(QStringLiteral("Экспортировано участников: %1").arg(rows.size()), false);
    return true;
}

void DashboardController::exportHistoryCsv(const QUrl &fileUrl, const QVariantMap &history)
{
    if (!fileUrl.isLocalFile()) {
        emit toast(QStringLiteral("Не удалось определить путь для сохранения файла."), true);
        return;
    }

    const QVariantList points = history.value(QStringLiteral("pensioners")).toList();
    if (points.isEmpty()) {
        emit toast(QStringLiteral("Нет данных для экспорта."), true);
        return;
    }

    const QVariantList volunteers = history.value(QStringLiteral("volunteers")).toList();
    const bool monthly = history.value(QStringLiteral("group")).toString() == QLatin1String("month");

    QStringList lines;
    lines.append(monthly ? QStringLiteral("month;new_participants;volunteers")
                         : QStringLiteral("date;pensioners;volunteers"));

    auto countText = [](const QVariant &value) {
        return value.isValid() && !value.isNull() ? QString::number(value.toLongLong())
                                                   : QString();
    };

    for (int index = 0; index < points.size(); ++index) {
        const QVariantMap point = points.at(index).toMap();
        QString volunteerCount;
        if (index < volunteers.size())
            volunteerCount = countText(volunteers.at(index).toMap().value(QStringLiteral("count")));

        lines.append(QStringList{point.value(QStringLiteral("date")).toString(),
                                 countText(point.value(QStringLiteral("count"))),
                                 volunteerCount}
                         .join(QLatin1Char(';')));
    }

    QFile file(fileUrl.toLocalFile());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit toast(QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()), true);
        return;
    }

    const QByteArray payload = QByteArrayLiteral("\xEF\xBB\xBF")
        + (lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n")).toUtf8();
    if (file.write(payload) < 0) {
        emit toast(QStringLiteral("Не удалось записать файл: %1").arg(file.errorString()), true);
        return;
    }
    file.close();
#ifdef Q_OS_UNIX
    QFile::setPermissions(file.fileName(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    emit toast(QStringLiteral("История экспортирована."), false);
}

QVariantMap DashboardController::settingsMap() const
{
    return settings_.toMap();
}

void DashboardController::saveSettings(const QVariantMap &values)
{
    const QString oldPath = settings_.databasePath();
    const QString oldTheme = settings_.theme();
    const QString oldPrefix = settings_.projectTagPrefix();
    const QStringList oldNames = settings_.projectTagNames();

    settings_.updateFromMap(values);

    const QString newPath = settings_.databasePath();
    const bool projectTagsChanged = oldPrefix != settings_.projectTagPrefix()
        || oldNames != settings_.projectTagNames();
    if (projectTagsChanged || oldPath != newPath)
        settings_.clearTagSelection();

    if (oldPath != newPath) {
        db_.close();
        QString error;
        if (!db_.open(newPath, &error)) {
            lastError_ = error;
            clearDataState();
        } else {
            refreshAfterDatabaseChange();
        }
    } else {
        loadReferenceCache();
        loadTagsAndSelection();
        recomputeMetrics();
        reloadParticipants();
    }

    configureTimers();

    if (oldTheme != settings_.theme())
        emit themeChanged();

    ++dataRevision_;
    emit dataRevisionChanged();
    emit settingsChanged();
    emit metricsChanged();
    emit participantsChanged();
    emit toast(QStringLiteral("Настройки сохранены."), false);
}

void DashboardController::checkConnection(const QVariantMap &values)
{
    if (checkingConnection_)
        return;

    SyncConfig config = settings_.syncConfig();
    auto overrideText = [&values](const char *key, QString &target) {
        const QString name = QString::fromLatin1(key);
        if (values.contains(name))
            target = values.value(name).toString().trimmed();
    };
    overrideText("apiKey", config.apiKey);
    overrideText("authUrl", config.authUrl);
    overrideText("usersUrl", config.usersUrl);
    overrideText("managersUrl", config.managersUrl);
    overrideText("companyApi", config.companyApi);

    if (config.apiKey.isEmpty()) {
        emit connectionChecked(false, QStringLiteral("API-ключ не задан."));
        return;
    }

    checkingConnection_ = true;
    emit connectionStateChanged();

    connectionWatcher_.setFuture(QtConcurrent::run([config]() {
        CrmClient client(config);
        QString error;
        if (!client.authenticate(&error))
            return error;
        return QString();
    }));
}

void DashboardController::syncNow(bool forceFull)
{
    if (syncing_)
        return;
    if (!apiKeyConfigured()) {
        emit toast(QStringLiteral("Сначала укажите API-ключ CRM в настройках."), true);
        return;
    }
    sync_.start(forceFull);
}

void DashboardController::setTheme(const QString &theme)
{
    const QString normalized = theme == QLatin1String("light") ? QStringLiteral("light")
                                                               : QStringLiteral("dark");
    if (settings_.theme() == normalized)
        return;

    settings_.setTheme(normalized);

    emit themeChanged();
    emit settingsChanged();
}

QVariantMap DashboardController::seriesPoint(const QDate &date,
                                             const QVariant &count,
                                             bool monthly)
{
    QVariantMap point;
    point.insert(QStringLiteral("date"),
                 monthly ? date.toString(QStringLiteral("yyyy-MM")) : date.toString(Qt::ISODate));
    point.insert(QStringLiteral("count"), count);
    return point;
}

QVariantMap DashboardController::history(const QString &period, const QString &group,
                                         const QString &startText, const QString &endText) const
{
    QVariantMap result;
    result.insert(QStringLiteral("period"), period);
    result.insert(QStringLiteral("group"), group);
    result.insert(QStringLiteral("source"), QStringLiteral("none"));
    result.insert(QStringLiteral("approximate"), false);
    result.insert(QStringLiteral("error"), QString());
    result.insert(QStringLiteral("pensioners"), QVariantList());
    result.insert(QStringLiteral("volunteers"), QVariantList());

    auto fail = [&result](const QString &message) {
        result.insert(QStringLiteral("error"), message);
        return result;
    };

    const bool monthly = group == QLatin1String("month");
    const QString rangeStart = startText.trimmed();
    const QString rangeEnd = endText.trimmed();
    const bool custom = !rangeStart.isEmpty() || !rangeEnd.isEmpty();
    const QDate today = QDate::currentDate();
    QDate start;
    QDate end;

    if (custom) {
        if (rangeStart.isEmpty() || rangeEnd.isEmpty())
            return fail(QStringLiteral("Выберите обе даты интервала."));

        start = QDate::fromString(rangeStart, Qt::ISODate);
        end = QDate::fromString(rangeEnd, Qt::ISODate);
        if (!start.isValid() || !end.isValid())
            return fail(QStringLiteral("Некорректная дата интервала."));
        if (start > end)
            return fail(QStringLiteral("Дата начала не может быть позже даты окончания."));
        if (start.daysTo(end) > kMaxHistoryDays)
            return fail(QStringLiteral("Максимальный интервал — %1 дней.").arg(kMaxHistoryDays));
        result.insert(QStringLiteral("period"), QStringLiteral("custom"));
    } else {
        end = today;
        if (period == QLatin1String("all")) {
            start = db_.minSnapshotDate();
            if (!start.isValid())
                start = parseIsoDate(settings_.projectStartDate());
            if (!start.isValid())
                start = end.addDays(-kMaxHistoryDays);
        } else {
            bool ok = false;
            const int days = periodToDays(period, &ok);
            if (!ok)
                return fail(QStringLiteral("Неизвестный период."));
            start = end.addDays(-(days - 1));
        }

        if (monthly && period != QLatin1String("all") && period.endsWith(QLatin1Char('m'))) {
            const int months = period.left(period.size() - 1).toInt();
            if (months > 0)
                start = startOfMonth(end).addMonths(-(months - 1));
        }

        if (!start.isValid() || start > end)
            return fail(QStringLiteral("Некорректный период."));
        if (start.daysTo(end) > kMaxHistoryDays)
            return fail(QStringLiteral("Максимальный интервал — %1 дней.").arg(kMaxHistoryDays));
    }

    result.insert(QStringLiteral("custom"), custom);
    result.insert(QStringLiteral("start"), start.toString(Qt::ISODate));
    result.insert(QStringLiteral("end"), end.toString(Qt::ISODate));

    QSet<qint64> selected;
    for (qint64 id : selectedIds_)
        selected.insert(id);
    if (selected.isEmpty())
        return result;

    QSet<qint64> prefixIds;
    for (const TagRow &tag : allTags_) {
        if (matchesProjectTag(tag.name))
            prefixIds.insert(tag.id);
    }
    const bool useSnapshots = !prefixIds.isEmpty() && selected == prefixIds;

    QVariantList pensioners;
    QVariantList volunteers;

    if (useSnapshots) {
        result.insert(QStringLiteral("source"), QStringLiteral("snapshots"));

        const QVector<SnapshotRow> rows = db_.snapshots(start, end);
        SnapshotRow baseline;
        const bool hasBaseline = db_.snapshotBefore(start, &baseline);
        bool approximate = hasBaseline && baseline.source == QLatin1String("backfill");
        for (const SnapshotRow &row : rows) {
            if (row.source == QLatin1String("backfill"))
                approximate = true;
        }
        result.insert(QStringLiteral("approximate"), approximate);

        int previousProject = hasBaseline ? baseline.projectUsers : -1;
        int previousVolunteers = hasBaseline ? baseline.volunteers : -1;

        if (monthly) {
            int currentProject = previousProject;
            int currentVolunteers = previousVolunteers;
            int index = 0;

            for (QDate cursor = startOfMonth(start); cursor <= end; cursor = cursor.addMonths(1)) {
                QDate monthEnd = cursor.addMonths(1).addDays(-1);
                if (monthEnd > end)
                    monthEnd = end;

                while (index < rows.size() && rows.at(index).date <= monthEnd) {
                    currentProject = rows.at(index).projectUsers;
                    currentVolunteers = rows.at(index).volunteers;
                    ++index;
                }

                const QVariant projectCount =
                    (currentProject >= 0 && previousProject >= 0)
                    ? QVariant(currentProject - previousProject)
                    : QVariant();
                const QVariant volunteerCount =
                    (currentVolunteers >= 0 && previousVolunteers >= 0)
                    ? QVariant(currentVolunteers - previousVolunteers)
                    : QVariant();

                pensioners.append(seriesPoint(cursor, projectCount, true));
                volunteers.append(seriesPoint(cursor, volunteerCount, true));

                previousProject = currentProject;
                previousVolunteers = currentVolunteers;
            }
        } else {
            int currentProject = previousProject;
            int currentVolunteers = previousVolunteers;
            int index = 0;

            for (QDate cursor = start; cursor <= end; cursor = cursor.addDays(1)) {
                while (index < rows.size() && rows.at(index).date <= cursor) {
                    currentProject = rows.at(index).projectUsers;
                    currentVolunteers = rows.at(index).volunteers;
                    ++index;
                }
                pensioners.append(seriesPoint(
                    cursor, currentProject >= 0 ? QVariant(currentProject) : QVariant(), false));
                volunteers.append(seriesPoint(
                    cursor, currentVolunteers >= 0 ? QVariant(currentVolunteers) : QVariant(), false));
            }
        }
    } else {
        result.insert(QStringLiteral("source"), QStringLiteral("tags"));
        result.insert(QStringLiteral("approximate"), true);

        const QVector<QDate> created = db_.createdDatesForTags(selectedIds_);

        if (monthly) {
            int previous = 0;
            for (const QDate &day : created) {
                if (day.isValid() && day < start)
                    ++previous;
            }

            for (QDate cursor = startOfMonth(start); cursor <= end; cursor = cursor.addMonths(1)) {
                QDate monthEnd = cursor.addMonths(1).addDays(-1);
                if (monthEnd > end)
                    monthEnd = end;

                int value = 0;
                for (const QDate &day : created) {
                    if (day.isValid() && day <= monthEnd)
                        ++value;
                }
                pensioners.append(seriesPoint(cursor, QVariant(value - previous), true));
                previous = value;
            }
        } else {
            QHash<QDate, int> perDay;
            int current = 0;
            for (const QDate &day : created) {
                if (!day.isValid())
                    continue;
                if (day < start)
                    ++current;
                else if (day <= end)
                    perDay[day] += 1;
            }

            for (QDate cursor = start; cursor <= end; cursor = cursor.addDays(1)) {
                current += perDay.value(cursor, 0);
                pensioners.append(seriesPoint(cursor, QVariant(current), false));
            }
        }
    }

    result.insert(QStringLiteral("pensioners"), pensioners);
    result.insert(QStringLiteral("volunteers"), volunteers);
    return result;
}
