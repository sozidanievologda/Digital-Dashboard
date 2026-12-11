#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>

#include "types.h"

class CrmClient
{
public:
    using ProgressFn = std::function<void(const QString &message, int percent)>;

    explicit CrmClient(SyncConfig config);

    bool authenticate(QString *error = nullptr);
    bool fetchUsers(const QDateTime &since,
                    QVector<UserRow> *users,
                    QString *error = nullptr,
                    const ProgressFn &progress = {});
    bool fetchManagers(QVector<ManagerRow> *managers,
                       QString *error = nullptr,
                       const ProgressFn &progress = {});
    bool fetchReference(const QString &path,
                        QVector<ReferenceRow> *rows,
                        QString *error = nullptr);
    bool createUser(const UserWriteData &data, UserRow *created,
                    QString *error = nullptr);
    bool updateUser(qint64 id, const UserWriteData &data, QString *error = nullptr);
    bool deleteUser(qint64 id, QString *error = nullptr);
    bool setUserTags(qint64 id, const QVector<qint64> &tagIds,
                     QString *error = nullptr);
    bool clearUserAttribute(qint64 id, const QString &alias, bool select,
                            QString *error = nullptr);
    bool fetchUserComments(qint64 userId, QVector<UserCommentRow> *comments,
                           QString *error = nullptr);
    bool createUserComment(qint64 userId, const QString &body, bool showToUser,
                           UserCommentRow *created, QString *error = nullptr);
    bool updateUserComment(qint64 commentId, const QString &body, bool showToUser,
                           UserCommentRow *updated, QString *error = nullptr);
    bool deleteUserComment(qint64 commentId, QString *error = nullptr);

private:
    struct Response
    {
        bool ok = false;
        int status = 0;
        QJsonDocument json;
        QString error;
    };

    bool ensureToken(QString *error);
    Response perform(const QByteArray &verb,
                     const QUrl &url,
                     const QJsonDocument *body,
                     bool withToken,
                     bool retrySafe = true);
    Response sendOnce(const QByteArray &verb,
                      const QUrl &url,
                      const QJsonDocument *body,
                      bool withToken,
                      QString *authError);
    bool fetchPages(const QString &base,
                    const QStringList &keys,
                    const QList<QPair<QString, QString>> &extra,
                    const QString &label,
                    const std::function<void(const QJsonObject &)> &parse,
                    QString *error,
                    const ProgressFn &progress,
                    int *loaded);

    static QUrl withParams(const QString &base, const QList<QPair<QString, QString>> &params);
    static QUrl userUrl(const QString &base, qint64 id);
    static QJsonObject userPayload(const UserWriteData &data);
    static QJsonArray extractItems(const QJsonDocument &document,
                                   const QStringList &keys,
                                   qint64 *total = nullptr);
    static QString responseError(const QJsonDocument &document, const QString &fallback);
    static UserRow parseUser(const QJsonObject &object);
    static ManagerRow parseManager(const QJsonObject &object);
    static UserCommentRow parseComment(const QJsonObject &object);

    SyncConfig config_;
    QNetworkAccessManager manager_;
    QString token_;
    QDateTime expiresAt_;
};
