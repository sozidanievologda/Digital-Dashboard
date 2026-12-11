#pragma once

#include <QFutureWatcher>
#include <QColor>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QVector>

#include "appsettings.h"
#include "database.h"
#include "models.h"
#include "syncservice.h"
#include "types.h"

class DashboardController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(TagListModel *tags READ tagModel CONSTANT)
    Q_PROPERTY(ParticipantListModel *participants READ participantModel CONSTANT)

    Q_PROPERTY(int projectUsers READ projectUsers NOTIFY metricsChanged)
    Q_PROPERTY(int volunteers READ volunteers NOTIFY metricsChanged)
    Q_PROPERTY(int totalUsers READ totalUsers NOTIFY metricsChanged)
    Q_PROPERTY(int selectedTagCount READ selectedTagCount NOTIFY metricsChanged)
    Q_PROPERTY(int totalTagCount READ totalTagCount NOTIFY metricsChanged)
    Q_PROPERTY(bool allTagsSelected READ allTagsSelected NOTIFY metricsChanged)
    Q_PROPERTY(QString dataStatus READ dataStatus NOTIFY metricsChanged)
    Q_PROPERTY(QString lastUpdated READ lastUpdated NOTIFY metricsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY metricsChanged)
    Q_PROPERTY(int participantTotal READ participantTotal NOTIFY participantsChanged)
    Q_PROPERTY(int displayedParticipants READ displayedParticipants NOTIFY participantsChanged)
    Q_PROPERTY(bool searchAllUsers READ searchAllUsers NOTIFY searchScopeChanged)
    Q_PROPERTY(int outsideProjectMatches READ outsideProjectMatches NOTIFY participantsChanged)
    Q_PROPERTY(QVariantMap participantFilters READ participantFilters NOTIFY filtersChanged)
    Q_PROPERTY(int activeFilterCount READ activeFilterCount NOTIFY filtersChanged)
    Q_PROPERTY(QString sortKey READ sortKey NOTIFY sortChanged)
    Q_PROPERTY(bool sortAscending READ sortAscending NOTIFY sortChanged)

    Q_PROPERTY(bool syncing READ syncing NOTIFY syncStateChanged)
    Q_PROPERTY(int syncProgress READ syncProgress NOTIFY syncStateChanged)
    Q_PROPERTY(QString syncMessage READ syncMessage NOTIFY syncStateChanged)
    Q_PROPERTY(bool checkingConnection READ checkingConnection NOTIFY connectionStateChanged)
    Q_PROPERTY(bool participantMutationBusy READ participantMutationBusy
               NOTIFY participantMutationBusyChanged)
    Q_PROPERTY(bool commentMutationBusy READ commentMutationBusy
               NOTIFY commentStateChanged)

    Q_PROPERTY(QString theme READ theme NOTIFY themeChanged)
    Q_PROPERTY(bool apiKeyConfigured READ apiKeyConfigured NOTIFY settingsChanged)
    Q_PROPERTY(QString databasePath READ databasePath NOTIFY settingsChanged)
    Q_PROPERTY(int dataRevision READ dataRevision NOTIFY dataRevisionChanged)

public:
    explicit DashboardController(QObject *parent = nullptr);
    ~DashboardController() override;

    void initialize(bool background = true);

    TagListModel *tagModel() { return &tags_; }
    ParticipantListModel *participantModel() { return &participants_; }

    int projectUsers() const { return projectUsers_; }
    int volunteers() const { return volunteers_; }
    int totalUsers() const { return totalUsers_; }
    int selectedTagCount() const { return tags_.selectedCount(); }
    int totalTagCount() const { return tags_.totalCount(); }
    bool allTagsSelected() const { return tags_.allSelected(); }
    QString dataStatus() const { return dataStatus_; }
    QString lastUpdated() const { return lastUpdated_; }
    QString lastError() const { return lastError_; }
    int participantTotal() const { return participantRows_.size(); }
    int displayedParticipants() const { return participants_.rowCount(); }
    bool searchAllUsers() const { return searchAllUsers_; }
    int outsideProjectMatches() const { return outsideProjectMatches_; }
    QVariantMap participantFilters() const;
    int activeFilterCount() const;
    QString sortKey() const { return sortKey_; }
    bool sortAscending() const { return sortAscending_; }

    bool syncing() const { return syncing_; }
    int syncProgress() const { return syncProgress_; }
    QString syncMessage() const { return syncMessage_; }
    bool checkingConnection() const { return checkingConnection_; }
    bool participantMutationBusy() const { return participantMutationBusy_; }
    bool commentMutationBusy() const { return commentMutationBusy_; }

    QString theme() const { return settings_.theme(); }
    bool apiKeyConfigured() const { return !settings_.apiKey().trimmed().isEmpty(); }
    QString databasePath() const;
    int dataRevision() const { return dataRevision_; }

    Q_INVOKABLE QVariantMap settingsMap() const;
    Q_INVOKABLE void saveSettings(const QVariantMap &values);
    Q_INVOKABLE void checkConnection(const QVariantMap &values);
    Q_INVOKABLE void syncNow(bool forceFull = false);

    Q_INVOKABLE void setTagSelected(qint64 id, bool selected);
    Q_INVOKABLE void setAllTagsSelected(bool selected);
    Q_INVOKABLE bool addTag(const QString &name);
    Q_INVOKABLE void removeTag(qint64 id);

    Q_INVOKABLE void setSearch(const QString &search);
    Q_INVOKABLE void setSearchAllUsers(bool allUsers);
    // Changes the search scope for the current session without persisting it
    // to QSettings. Used by non-GUI clients (MCP) that must not alter the app settings.
    void applySearchAllUsers(bool allUsers);
    Q_INVOKABLE void setParticipantFilters(const QVariantMap &filters);
    Q_INVOKABLE void applyParticipantView(const QVariantMap &view);
    Q_INVOKABLE QVariantMap filterOptions() const;
    Q_INVOKABLE void setSort(const QString &key, bool ascending);
    Q_INVOKABLE void showMoreParticipants();
    Q_INVOKABLE QVariantList participantIds() const;
    Q_INVOKABLE void setParticipantsInWork(const QVariantList &ids, bool inWork);
    Q_INVOKABLE bool addLocalTagToParticipants(const QVariantList &ids, qint64 tagId);
    Q_INVOKABLE void exportCsvSelection(const QVariantList &ids, const QUrl &fileUrl);
    Q_INVOKABLE QVariantList quickSearch(const QString &query, int limit = 6) const;
    Q_INVOKABLE QString highlight(const QString &text, const QColor &color) const;
    Q_INVOKABLE void exportCsv(const QUrl &fileUrl);
    Q_INVOKABLE QVariantMap participantDetail(qint64 userId) const;
    Q_INVOKABLE QVariantList referenceOptions(const QString &kind) const;
    Q_INVOKABLE QVariantList crmTags() const;
    Q_INVOKABLE void createParticipant(const QVariantMap &values);
    Q_INVOKABLE void updateParticipant(qint64 userId, const QVariantMap &values);
    Q_INVOKABLE void deleteParticipant(qint64 userId);
    Q_INVOKABLE void setParticipantCrmTags(qint64 userId, const QVariantList &tagIds);
    Q_INVOKABLE void loadParticipantComments(qint64 userId);
    Q_INVOKABLE void addParticipantComment(qint64 userId, const QString &body, bool showToUser);
    Q_INVOKABLE void updateParticipantComment(qint64 commentId, qint64 userId,
                                             const QString &body, bool showToUser);
    Q_INVOKABLE void deleteParticipantComment(qint64 commentId, qint64 userId);
    Q_INVOKABLE bool addParticipantNote(qint64 userId, const QString &body);
    // Same as addParticipantNote but returns the new local note id (0 on failure).
    qint64 addParticipantNoteReturningId(qint64 userId, const QString &body);
    Q_INVOKABLE bool updateParticipantNote(qint64 noteId, const QString &body);
    Q_INVOKABLE bool deleteParticipantNote(qint64 noteId);
    Q_INVOKABLE bool restoreParticipantNote(qint64 userId, const QString &author,
                                             const QString &body);
    Q_INVOKABLE QVariantMap history(const QString &period, const QString &group,
                                    const QString &start = QString(),
                                    const QString &end = QString()) const;
    Q_INVOKABLE void exportHistoryCsv(const QUrl &fileUrl, const QVariantMap &history);
    Q_INVOKABLE void setTheme(const QString &theme);

signals:
    void metricsChanged();
    void participantsChanged();
    void syncStateChanged();
    void searchScopeChanged();
    void filtersChanged();
    void sortChanged();
    void connectionStateChanged();
    void settingsChanged();
    void themeChanged();
    void dataRevisionChanged();
    void toast(const QString &message, bool error);
    void connectionChecked(bool ok, const QString &message);
    void syncFinished(bool ok, const QString &message);
    void participantMutationBusyChanged();
    void participantMutationFinished(bool ok, const QString &message, qint64 userId,
                                     const QString &operation);
    void commentStateChanged();
    void participantCommentsLoaded(qint64 userId, const QVariantList &comments,
                                   const QString &error);
    void participantCommentMutationFinished(bool ok, const QString &message, qint64 userId,
                                            qint64 commentId);

private:
    bool matchesProjectTag(const QString &name) const;
    void loadReferenceCache();
    void loadTagsAndSelection();
    void persistSelection();
    void recomputeMetrics();
    void reloadParticipants();
    void updateParticipantModel();
    bool matchesParticipantFilters(const ParticipantRow &row) const;
    bool writeParticipantsCsv(const QVector<ParticipantRow> &rows, const QUrl &fileUrl);
    void startParticipantMutation(const QString &operation, const UserWriteData &data,
                                  const QVector<qint64> &tagIds = {});
    void handleParticipantMutation();
    void startCommentMutation(const QString &operation, qint64 commentId, qint64 userId,
                              const QString &body, bool showToUser);
    void handleCommentMutation();
    void configureTimers();
    void refreshAfterDatabaseChange();
    void clearDataState();
    void updateNoteCount(qint64 userId);

    static int ageFromBirthday(const QString &birthday);
    static QString ageGroupKey(int age);
    static QString referenceLabel(const QHash<qint64, QString> &map, int id);
    static QVariantMap seriesPoint(const QDate &date, const QVariant &count, bool monthly);

    AppSettings settings_;
    Database db_;
    SyncService sync_;
    TagListModel tags_;
    ParticipantListModel participants_;

    QVector<TagRow> allTags_;
    QSet<qint64> customIds_;
    QVector<qint64> selectedIds_;
    QVector<ParticipantRow> participantRows_;

    QHash<qint64, QString> clientStatuses_;
    QHash<qint64, QString> advSources_;
    QHash<qint64, QString> createSources_;

    QString search_;
    QStringList searchTokens_;
    bool searchAllUsers_ = false;
    QString sortKey_ = QStringLiteral("relevance");
    bool sortAscending_ = true;
    int displayLimit_ = 200;
    QString filterCity_ = QStringLiteral("all");
    QString filterAge_ = QStringLiteral("all");
    QString filterSex_ = QStringLiteral("all");
    QString filterStatus_ = QStringLiteral("all");
    QString filterSource_ = QStringLiteral("all");
    QString filterContacts_ = QStringLiteral("all");
    QString filterNotes_ = QStringLiteral("all");
    QString filterCreated_ = QStringLiteral("all");
    QString filterWork_ = QStringLiteral("all");
    int outsideProjectMatches_ = 0;
    int projectUsers_ = 0;
    int volunteers_ = 0;
    int totalUsers_ = 0;
    QString dataStatus_ = QStringLiteral("empty");
    QString lastUpdated_ = QStringLiteral("—");
    QString lastError_;

    bool syncing_ = false;
    int syncProgress_ = 0;
    QString syncMessage_;
    bool checkingConnection_ = false;
    int dataRevision_ = 0;

    QTimer refreshTimer_;
    QTimer statusTimer_;
    QFutureWatcher<QString> connectionWatcher_;
    QFutureWatcher<UserMutationResult> participantWatcher_;
    bool participantMutationBusy_ = false;
    QString participantMutationOperation_;
    qint64 participantMutationId_ = 0;
    UserWriteData participantMutationData_;
    QVector<qint64> participantMutationTagIds_;

    QFutureWatcher<UserCommentsResult> commentsWatcher_;
    QFutureWatcher<UserCommentMutationResult> commentMutationWatcher_;
    qint64 commentsUserId_ = 0;
    bool commentMutationBusy_ = false;
    QString commentMutationOperation_;
    qint64 commentMutationCommentId_ = 0;
    qint64 commentMutationUserId_ = 0;
    QString commentMutationBody_;
    bool commentMutationShowToUser_ = true;
};
