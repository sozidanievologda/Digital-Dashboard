#pragma once

#include <QDate>
#include <QHash>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

#include "types.h"

class Database
{
public:
    explicit Database(QString connectionName);
    ~Database();

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    bool open(const QString &path, QString *error = nullptr);
    void close();
    bool isOpen() const;
    QString path() const;
    QString lastError() const;

    QString meta(const QString &key, const QString &fallback = QString()) const;
    void setMeta(const QString &key, const QString &value);

    int countUsers() const;
    int countProjectUsers() const;
    int countManagers() const;
    int countUsersForTags(const QVector<qint64> &tagIds) const;
    QSet<qint64> managerIdsForTags(const QVector<qint64> &tagIds) const;

    QVector<TagRow> tagsWithCounts() const;
    QSet<qint64> customTagIds() const;
    bool addCustomTag(qint64 tagId);
    bool removeCustomTag(qint64 tagId);

    bool replaceUsers(const QVector<UserRow> &users, const QSet<qint64> &projectIds);
    bool upsertUsers(const QVector<UserRow> &users, const QSet<qint64> &projectIds);
    bool setProjectUsers(const QSet<qint64> &projectUserIds);
    bool replaceManagers(const QVector<ManagerRow> &managers);
    bool replaceReference(const QString &table, const QVector<ReferenceRow> &rows);

    QVector<UserRow> selectedUsers(const QVector<qint64> &tagIds) const;
    QVector<UserRow> allUsers() const;
    UserRow userById(qint64 id) const;
    QVariantMap userDetails(qint64 id) const;
    bool deleteUser(qint64 id);
    QHash<qint64, QVector<UserTag>> tagsForUsers(const QVector<qint64> &userIds) const;
    QHash<qint64, QString> referenceMap(const QString &table) const;

    QVector<NoteRow> notesForUser(qint64 userId) const;
    QHash<qint64, int> noteCounts() const;
    NoteRow noteById(qint64 noteId) const;
    bool addNote(qint64 userId, const QString &author, const QString &body, NoteRow *created = nullptr);
    bool updateNote(qint64 noteId, const QString &body);
    bool deleteNote(qint64 noteId);

    QHash<qint64, QStringList> localTagsForUsers(const QVector<qint64> &userIds) const;
    QSet<qint64> inWorkUserIds() const;
    bool addLocalTags(const QVector<qint64> &userIds, qint64 tagId);
    bool setUsersInWork(const QVector<qint64> &userIds, bool inWork);
    bool setUserTags(qint64 userId, const QVector<qint64> &tagIds, bool isProject);

    QVector<QDate> createdDatesForTags(const QVector<qint64> &tagIds) const;
    QVector<QDate> allUserCreatedDates() const;
    QVector<QDate> projectCreatedDates() const;
    QVector<QDate> managerCreatedDates() const;
    QVector<QDate> managerCreatedDatesForIds(const QSet<qint64> &managerIds) const;

    bool upsertSnapshot(const SnapshotRow &row);
    bool insertSnapshots(const QVector<SnapshotRow> &rows);
    bool replaceSnapshots(const QVector<SnapshotRow> &rows);
    bool latestSnapshot(SnapshotRow *row) const;
    bool snapshotBefore(const QDate &day, SnapshotRow *row) const;
    QVector<SnapshotRow> snapshots(const QDate &start, const QDate &end) const;
    QDate minSnapshotDate() const;

private:
    bool initSchema(QString *error);
    bool execSimple(const QString &sql);
    void setError(const QString &error) const;

    mutable QString lastError_;
    QSqlDatabase db_;
    QString connectionName_;
    QString path_;
};
