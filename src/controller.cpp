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
}

DashboardController::~DashboardController()
{
    refreshTimer_.stop();
    statusTimer_.stop();
}

void DashboardController::initialize()
{
    QString error;
    if (!db_.open(settings_.databasePath(), &error)) {
        lastError_ = error;
        dataStatus_ = QStringLiteral("error");
        emit metricsChanged();
        emit participantsChanged();
        emit settingsChanged();
        configureTimers();
        return;
    }

    refreshAfterDatabaseChange();
    configureTimers();
    emit settingsChanged();

    if (apiKeyConfigured() && dataStatus_ != QLatin1String("live")) {
        QTimer::singleShot(800, this, [this]() {
            if (!syncing_)
                syncNow(false);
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
    const QHash<qint64, int> noteCounts = db_.noteCounts();

    QSet<qint64> projectTagIds;
    for (qint64 id : tags_.allIds())
        projectTagIds.insert(id);

    struct RankedRow
    {
        UserRow row;
        int score = 0;
    };

    QVector<RankedRow> matched;
    matched.reserve(rows.size());
    for (const UserRow &row : rows) {
        const SearchFields fields = buildSearchFields(row, tagMap.value(row.id));
        if (!matchesSearch(fields, searchTokens_))
            continue;
        matched.append({row, searchScore(fields, searchTokens_)});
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
    std::sort(matched.begin(), matched.end(), [&collator](const RankedRow &left, const RankedRow &right) {
        if (left.score != right.score)
            return left.score > right.score;
        const int result = collator.compare(left.row.name, right.row.name);
        if (result != 0)
            return result < 0;
        return left.row.id < right.row.id;
    });

    participantRows_.reserve(matched.size());
    for (const RankedRow &ranked : matched) {
        const UserRow &row = ranked.row;
        ParticipantRow item;
        item.id = row.id;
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
        for (const UserTag &tag : tagMap.value(row.id)) {
            item.tags.append(tag.name);
            if (projectTagIds.contains(tag.id)) {
                item.isProject = true;
                ++item.projectActivities;
            }
        }

        participantRows_.append(item);
    }

    participants_.setParticipants(participantRows_);
    emit participantsChanged();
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
    searchAllUsers_ = allUsers;
    settings_.setSearchAllUsers(allUsers);
    emit searchScopeChanged();
    reloadParticipants();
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
    const QHash<qint64, int> noteCounts = db_.noteCounts();
    const QVector<qint64> projectTagIds = tags_.allIds();

    struct Match
    {
        UserRow row;
        QVector<UserTag> tags;
        int score = 0;
        bool isProject = false;
    };

    QVector<Match> matches;
    for (const UserRow &row : rows) {
        const QVector<UserTag> userTags = tagMap.value(row.id);
        const SearchFields fields = buildSearchFields(row, userTags);
        if (!matchesSearch(fields, tokens))
            continue;

        Match match;
        match.row = row;
        match.tags = userTags;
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
        tags.reserve(match.tags.size());
        for (const UserTag &tag : match.tags)
            tags.append(tag.name);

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

    QSet<qint64> projectTagIds;
    for (qint64 id : tags_.allIds())
        projectTagIds.insert(id);

    QVariantList tags;
    int projectActivities = 0;
    bool isProject = false;
    for (const UserTag &tag : userTags) {
        const bool project = projectTagIds.contains(tag.id);
        QVariantMap tagMap;
        tagMap.insert(QStringLiteral("name"), tag.name);
        tagMap.insert(QStringLiteral("project"), project);
        tags.append(tagMap);
        if (project) {
            isProject = true;
            ++projectActivities;
        }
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
    detail.insert(QStringLiteral("birthday"), row.birthday);
    detail.insert(QStringLiteral("age"), age);
    detail.insert(QStringLiteral("ageGroup"), ageGroupKey(age));
    detail.insert(QStringLiteral("sex"), sex);
    detail.insert(QStringLiteral("status"), referenceLabel(clientStatuses_, row.clientStateId));
    detail.insert(QStringLiteral("advSource"), referenceLabel(advSources_, row.advSourceId));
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
    detail.insert(QStringLiteral("projectActivities"), projectActivities);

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

bool DashboardController::addParticipantNote(qint64 userId, const QString &body)
{
    if (db_.userById(userId).id <= 0) {
        emit toast(QStringLiteral("Участник не найден."), true);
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

    NoteRow created;
    if (!db_.addNote(userId, QStringLiteral("Куратор"), text, &created)) {
        emit toast(QStringLiteral("Не удалось сохранить заметку: %1").arg(db_.lastError()), true);
        return false;
    }

    updateNoteCount(userId);
    emit toast(QStringLiteral("Заметка добавлена."), false);
    return true;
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
    if (!fileUrl.isLocalFile()) {
        emit toast(QStringLiteral("Не удалось определить путь для сохранения файла."), true);
        return;
    }

    QFile file(fileUrl.toLocalFile());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit toast(QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()), true);
        return;
    }

    QStringList lines;
    lines.append(QStringLiteral(
        "ID;ФИО;В проекте;Город;Возраст;Возрастная группа;Пол;Статус клиента;Источник;"
        "Способ заведения;Активности;Теги"));

    for (const ParticipantRow &row : participantRows_) {
        QStringList cells;
        cells << QString::number(row.id);
        cells << csvCell(row.name);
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
        return;
    }
    file.close();
#ifdef Q_OS_UNIX
    QFile::setPermissions(file.fileName(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    emit toast(QStringLiteral("Экспортировано участников: %1").arg(participantRows_.size()), false);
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
