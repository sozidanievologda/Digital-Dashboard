#pragma once

#include <QDate>
#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

inline QDateTime parseIsoDateTime(const QString &value)
{
    if (value.isEmpty())
        return {};

    QDateTime parsed = QDateTime::fromString(value, Qt::ISODate);
    if (!parsed.isValid())
        parsed = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!parsed.isValid())
        return {};
    return parsed.toUTC();
}

inline QString toIsoDateTime(const QDateTime &value)
{
    return value.isValid() ? value.toUTC().toString(Qt::ISODate) : QString();
}

inline QString projectTagSignature(const QString &prefix, const QStringList &names)
{
    return prefix + QLatin1Char('\n') + names.join(QLatin1Char('\n'));
}

inline QDate parseIsoDate(const QString &value)
{
    return QDate::fromString(value.left(10), Qt::ISODate);
}

struct UserTag
{
    qint64 id = 0;
    QString name;
};

struct UserRow
{
    qint64 id = 0;
    QDateTime createdAt;
    QDateTime updatedAt;
    bool isProject = false;
    QString name;
    QString city;
    QString birthday;
    QString sex;
    QString phone;
    QString email;
    int clientStateId = -1;
    int advSourceId = -1;
    int createSourceId = -1;
    QVector<UserTag> tags;
    QVariantList attributes;
    QVector<qint64> filialIds;
    QVector<qint64> managerIds;
    QVariantMap links;
};

struct ManagerRow
{
    qint64 id = 0;
    QDateTime createdAt;
    QString name;
};

struct UserCommentRow
{
    qint64 id = 0;
    qint64 userId = 0;
    qint64 managerId = 0;
    QString comment;
    bool showToUser = true;
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct UserWriteData
{
    qint64 id = 0;
    QString name;
    QString email;
    QString phone;
    QString city;
    QString birthday;
    QString sex;
    int clientStateId = -1;
    int advSourceId = -1;
    // Names of the fields explicitly supplied by the caller. Partial updates
    // must not send or clear fields that are missing from this set.
    QSet<QString> fields;

    bool hasField(const QString &field) const { return fields.contains(field); }
};

struct UserMutationResult
{
    bool ok = false;
    QString error;
    UserRow user;
};

struct UserCommentsResult
{
    bool ok = false;
    QString error;
    QVector<UserCommentRow> comments;
};

struct UserCommentMutationResult
{
    bool ok = false;
    QString error;
    UserCommentRow comment;
};

struct TagRow
{
    qint64 id = 0;
    QString name;
    int users = 0;
    bool custom = false;
    bool selected = false;
};

struct SnapshotRow
{
    QDate date;
    QDateTime takenAt;
    int projectUsers = 0;
    int totalUsers = 0;
    int volunteers = 0;
    QString source;
};

struct ParticipantRow
{
    qint64 id = 0;
    QDateTime createdAt;
    QString name;
    QString city;
    QString birthday;
    QString sex;
    QString status;
    QString advSource;
    QString createSource;
    QStringList tags;
    QString contactText;
    int age = -1;
    QString ageGroup = QStringLiteral("unknown");
    int projectActivities = 0;
    int notesCount = 0;
    bool isProject = false;
    bool inWork = false;
};

struct NoteRow
{
    qint64 id = 0;
    qint64 userId = 0;
    QString author;
    QString body;
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct ReferenceRow
{
    qint64 id = 0;
    QString name;
};

struct SyncConfig
{
    QString apiKey;
    QString authUrl;
    QString usersUrl;
    QString managersUrl;
    QString companyApi;
    QString projectTagPrefix;
    QStringList projectTagNames;
    QString projectStartDate;
    QString databasePath;
    int fullSyncIntervalSeconds = 86400;
    int incrementalOverlapSeconds = 900;
};

struct SyncResult
{
    bool ok = false;
    QString error;
    QString mode;
    int loadedUsers = 0;
    int loadedManagers = 0;
    int projectUsers = 0;
    int totalUsers = 0;
    int volunteers = 0;
    QString finishedAt;
};
