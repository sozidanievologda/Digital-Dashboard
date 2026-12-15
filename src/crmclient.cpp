#include "crmclient.h"

#include <QDebug>
#include <QEventLoop>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QScopedPointer>
#include <QSet>
#include <QThread>
#include <QUrlQuery>

namespace {

constexpr int kPageLimit = 500;
constexpr int kMaxPages = 100;
constexpr int kRequestTimeoutMs = 30000;
constexpr int kAttempts = 3;

int intValue(const QJsonValue &value, int fallback = -1)
{
    bool ok = false;
    const int parsed = value.toVariant().toInt(&ok);
    return ok ? parsed : fallback;
}

QString textValue(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (value.isDouble())
        return QString::number(value.toDouble(), 'g', 15);
    if (value.isBool())
        return value.toBool() ? QStringLiteral("1") : QStringLiteral("0");
    return {};
}

}

CrmClient::CrmClient(SyncConfig config)
    : config_(std::move(config))
{
}

QUrl CrmClient::withParams(const QString &base, const QList<QPair<QString, QString>> &params)
{
    QUrl url(base);
    if (params.isEmpty())
        return url;
    QUrlQuery query(url);
    for (const auto &param : params)
        query.addQueryItem(param.first, param.second);
    url.setQuery(query);
    return url;
}

QUrl CrmClient::userUrl(const QString &base, qint64 id)
{
    QUrl url(base);
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/')))
        path.chop(1);
    url.setPath(path + QLatin1Char('/') + QString::number(id));
    return url;
}

QJsonObject CrmClient::userPayload(const UserWriteData &data)
{
    const bool creating = data.id <= 0;
    const auto hasField = [&data, creating](const char *name) {
        return creating || data.fields.contains(QString::fromLatin1(name));
    };

    QJsonObject payload;
    if (hasField("name"))
        payload.insert(QStringLiteral("name"), data.name.trimmed());
    if (hasField("phone"))
        payload.insert(QStringLiteral("phone"), data.phone.trimmed());
    if (hasField("email"))
        payload.insert(QStringLiteral("email"), data.email.trimmed());
    if (hasField("clientStateId") && data.clientStateId > 0)
        payload.insert(QStringLiteral("clientStateId"), data.clientStateId);
    if (hasField("advSourceId") && data.advSourceId > 0)
        payload.insert(QStringLiteral("advSourceId"), data.advSourceId);

    QJsonArray attributes;
    if (hasField("city") && !data.city.trimmed().isEmpty()) {
        QJsonObject city;
        city.insert(QStringLiteral("attributeAlias"), QStringLiteral("city"));
        city.insert(QStringLiteral("value"), data.city.trimmed());
        attributes.append(city);
    }

    const QDate birthday = parseIsoDate(data.birthday);
    if (hasField("birthday") && birthday.isValid()) {
        QJsonObject value;
        value.insert(QStringLiteral("attributeAlias"), QStringLiteral("birthday"));
        value.insert(QStringLiteral("value"), birthday.toString(Qt::ISODate));
        attributes.append(value);
    }

    if (hasField("sex")
        && (data.sex == QLatin1String("1") || data.sex == QLatin1String("2"))) {
        QJsonObject value;
        value.insert(QStringLiteral("attributeAlias"), QStringLiteral("sex"));
        value.insert(QStringLiteral("valueId"), data.sex.toInt());
        attributes.append(value);
    }

    if (creating || !attributes.isEmpty())
        payload.insert(QStringLiteral("attributes"), attributes);
    return payload;
}

QJsonArray CrmClient::extractItems(const QJsonDocument &document,
                                   const QStringList &keys,
                                   qint64 *total)
{
    if (document.isArray())
        return document.array();
    if (!document.isObject())
        return {};

    const QJsonObject root = document.object();

    if (total) {
        qint64 value = -1;
        const QJsonValue statsValue = root.value(QStringLiteral("stats"));
        if (statsValue.isObject()) {
            const QJsonObject stats = statsValue.toObject();
            for (const QString &key : {QStringLiteral("totalItems"), QStringLiteral("total")}) {
                const QJsonValue candidate = stats.value(key);
                if (candidate.isDouble() || candidate.isString()) {
                    value = candidate.toVariant().toLongLong();
                    break;
                }
            }
        }
        if (value < 0) {
            for (const QString &key : {QStringLiteral("totalItems"), QStringLiteral("total")}) {
                const QJsonValue candidate = root.value(key);
                if (candidate.isDouble() || candidate.isString()) {
                    value = candidate.toVariant().toLongLong();
                    break;
                }
            }
        }
        *total = value;
    }

    for (const QString &key : keys) {
        const QJsonValue value = root.value(key);
        if (value.isArray())
            return value.toArray();
    }

    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.value().isArray())
            return it.value().toArray();
    }
    return {};
}

QString CrmClient::responseError(const QJsonDocument &document, const QString &fallback)
{
    auto readObject = [](const QJsonObject &object) -> QString {
        for (const QString &key : {QStringLiteral("message"), QStringLiteral("error"),
                                   QStringLiteral("detail"), QStringLiteral("description")}) {
            const QJsonValue value = object.value(key);
            if (value.isString() && !value.toString().trimmed().isEmpty())
                return value.toString().trimmed();
        }
        return {};
    };

    if (document.isObject()) {
        const QString message = readObject(document.object());
        if (!message.isEmpty())
            return message;
    } else if (document.isArray() && !document.array().isEmpty()) {
        const QJsonValue first = document.array().first();
        if (first.isObject()) {
            const QString message = readObject(first.toObject());
            if (!message.isEmpty())
                return message;
        }
    }
    return fallback;
}

CrmClient::Response CrmClient::sendOnce(const QByteArray &verb,
                                        const QUrl &url,
                                        const QJsonDocument *body,
                                        bool withToken,
                                        QString *authError)
{
    Response response;

    if (withToken) {
        QString tokenError;
        if (!ensureToken(&tokenError)) {
            response.error = tokenError;
            if (authError)
                *authError = tokenError;
            return response;
        }
    }

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DigitalDashboard/1.0"));
    request.setTransferTimeout(kRequestTimeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    if (withToken)
        request.setRawHeader("x-access-token", token_.toUtf8());

    QScopedPointer<QNetworkReply> reply;
    const QByteArray payload = body ? body->toJson(QJsonDocument::Compact) : QByteArray();

    if (verb == "GET")
        reply.reset(manager_.get(request));
    else if (verb == "POST")
        reply.reset(manager_.post(request, payload));
    else if (verb == "PATCH")
        reply.reset(manager_.sendCustomRequest(request, QByteArrayLiteral("PATCH"), payload));
    else if (verb == "DELETE")
        reply.reset(manager_.deleteResource(request));
    else {
        response.error = QStringLiteral("Неподдерживаемый HTTP-метод: %1").arg(QString::fromLatin1(verb));
        return response;
    }

    if (!reply) {
        response.error = QStringLiteral("Не удалось создать сетевой запрос.");
        return response;
    }

    QEventLoop loop;
    QObject::connect(reply.data(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec();

    response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();

    if (!data.isEmpty()) {
        QJsonParseError parseError;
        response.json = QJsonDocument::fromJson(data, &parseError);
        if (parseError.error != QJsonParseError::NoError
            && (response.status == 0
                || (response.status >= 200 && response.status < 300))) {
            response.error = QStringLiteral("CRM вернула некорректный JSON: %1")
                                 .arg(parseError.errorString());
        }
    }

    if (response.status == 0) {
        response.error = reply->errorString();
        if (response.error.trimmed().isEmpty())
            response.error = QStringLiteral("Нет ответа от CRM.");
        return response;
    }

    const bool httpOk = response.status >= 200 && response.status < 300;
    if (!httpOk) {
        response.error = responseError(
            response.json,
            QStringLiteral("CRM отклонила запрос (HTTP %1)").arg(response.status));
    }

    response.ok = httpOk && response.error.isEmpty();
    return response;
}

CrmClient::Response CrmClient::perform(const QByteArray &verb,
                                       const QUrl &url,
                                       const QJsonDocument *body,
                                       bool withToken,
                                       bool retrySafe)
{
    Response last;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        Response response = sendOnce(verb, url, body, withToken, nullptr);

        if (response.ok)
            return response;

        if (withToken && response.status == 401) {
            token_.clear();
            expiresAt_ = {};
            QString error;
            if (!authenticate(&error)) {
                response.error = error;
                return response;
            }
            continue;
        }

        // 429 means the request was rejected before processing, so it is safe
        // to retry even for non-idempotent POSTs. Timeouts and 5xx responses
        // may have already changed server state, so only retry them for
        // idempotent requests.
        const bool retryableStatus = response.status == 0 || response.status == 429
            || response.status >= 500;
        const bool safeToRetry = retrySafe || response.status == 429;
        if (!retryableStatus || !safeToRetry || attempt == kAttempts - 1)
            return response;

        const int delay = 500 * (1 << attempt) + QRandomGenerator::global()->bounded(300);
        QThread::msleep(static_cast<unsigned long>(delay));
        last = response;
    }
    last.error = QStringLiteral("Не удалось выполнить запрос к CRM.");
    return last;
}

bool CrmClient::authenticate(QString *error)
{
    if (config_.apiKey.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("API-ключ не задан. Укажите его в настройках.");
        return false;
    }

    QJsonObject payload;
    payload.insert(QStringLiteral("apiKey"), config_.apiKey);
    const QJsonDocument document(payload);

    const Response response = perform(QByteArrayLiteral("POST"),
                                      QUrl(config_.authUrl),
                                      &document,
                                      false);
    if (!response.ok) {
        if (error)
            *error = QStringLiteral("Ошибка авторизации в CRM: %1").arg(response.error);
        return false;
    }

    const QJsonObject root = response.json.object();
    QString token = root.value(QStringLiteral("accessToken")).toString();
    if (token.isEmpty())
        token = root.value(QStringLiteral("token")).toString();
    if (token.isEmpty()) {
        if (error)
            *error = QStringLiteral("CRM не вернула accessToken.");
        return false;
    }

    token_ = token;
    expiresAt_ = parseIsoDateTime(root.value(QStringLiteral("expiresAt")).toVariant().toString());
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!expiresAt_.isValid() || expiresAt_ <= now)
        expiresAt_ = now.addSecs(3600);

    qInfo().noquote() << "CRM: авторизация успешна";
    return true;
}

bool CrmClient::ensureToken(QString *error)
{
    if (config_.apiKey.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("API-ключ не задан. Укажите его в настройках.");
        return false;
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (token_.isEmpty() || !expiresAt_.isValid() || now >= expiresAt_.addSecs(-60))
        return authenticate(error);
    return true;
}

bool CrmClient::fetchPages(const QString &base,
                           const QStringList &keys,
                           const QList<QPair<QString, QString>> &extra,
                           const QString &label,
                           const std::function<void(const QJsonObject &)> &parse,
                           QString *error,
                           const ProgressFn &progress,
                           int *loaded)
{
    QSet<qint64> seenIds;
    qint64 total = -1;
    int page = 0;
    int loadedCount = 0;

    while (page < kMaxPages) {
        QList<QPair<QString, QString>> params = extra;
        params.append(qMakePair(QStringLiteral("limit"), QString::number(kPageLimit)));
        params.append(qMakePair(QStringLiteral("offset"),
                                QString::number(static_cast<qint64>(page) * kPageLimit)));

        const Response response = perform(QByteArrayLiteral("GET"),
                                          withParams(base, params),
                                          nullptr,
                                          true);
        if (!response.ok) {
            if (error)
                *error = response.error;
            return false;
        }

        qint64 pageTotal = -1;
        const QJsonArray items = extractItems(response.json, keys, &pageTotal);
        if (page == 0)
            total = pageTotal;

        if (items.isEmpty())
            break;

        int newItems = 0;
        for (const QJsonValue &value : items) {
            if (!value.isObject())
                continue;
            const QJsonObject object = value.toObject();
            const qint64 id = object.value(QStringLiteral("id")).toVariant().toLongLong();
            if (id > 0) {
                if (seenIds.contains(id))
                    continue;
                seenIds.insert(id);
            }
            parse(object);
            ++newItems;
        }
        loadedCount += newItems;

        const qint64 totalPages = total > 0
            ? (total + kPageLimit - 1) / kPageLimit
            : -1;
        if (progress) {
            const int percent = totalPages > 0
                ? qMin(100, static_cast<int>(((page + 1) * 100) / totalPages))
                : -1;
            const QString message = totalPages > 0
                ? QStringLiteral("%1: страница %2 из %3").arg(label).arg(page + 1).arg(totalPages)
                : QStringLiteral("%1: страница %2").arg(label).arg(page + 1);
            progress(message, percent);
        }

        if (page > 0 && newItems == 0)
            break;

        ++page;
        if (totalPages > 0 && page >= totalPages)
            break;
        if (totalPages < 0 && items.size() < kPageLimit)
            break;
    }

    if (loaded)
        *loaded = loadedCount;
    qInfo().noquote() << label << ": загружено записей" << loadedCount;
    return true;
}

UserRow CrmClient::parseUser(const QJsonObject &object)
{
    UserRow user;
    user.id = object.value(QStringLiteral("id")).toVariant().toLongLong();
    if (user.id <= 0)
        return user;

    user.createdAt = parseIsoDateTime(object.value(QStringLiteral("createdAt")).toString());
    user.updatedAt = parseIsoDateTime(object.value(QStringLiteral("updatedAt")).toString());
    user.name = object.value(QStringLiteral("name")).toString();
    user.phone = object.value(QStringLiteral("phone")).toString();
    user.email = object.value(QStringLiteral("email")).toString();
    user.clientStateId = intValue(object.value(QStringLiteral("clientStateId")));
    user.advSourceId = intValue(object.value(QStringLiteral("advSourceId")));
    user.createSourceId = intValue(object.value(QStringLiteral("createSourceId")));

    const QJsonArray tags = object.value(QStringLiteral("tags")).toArray();
    for (const QJsonValue &value : tags) {
        if (!value.isObject())
            continue;
        const QJsonObject tagObject = value.toObject();
        UserTag tag;
        tag.id = tagObject.value(QStringLiteral("id")).toVariant().toLongLong();
        tag.name = tagObject.value(QStringLiteral("name")).toString();
        if (tag.id > 0)
            user.tags.append(tag);
    }

    QSet<qint64> managerIds;
    for (const QJsonValue &value : object.value(QStringLiteral("responsibles")).toArray()) {
        const qint64 managerId = value.toVariant().toLongLong();
        if (managerId > 0)
            managerIds.insert(managerId);
    }
    for (const QJsonValue &value : object.value(QStringLiteral("joins")).toArray()) {
        if (!value.isObject())
            continue;
        const qint64 managerId = value.toObject()
                                     .value(QStringLiteral("managerId"))
                                     .toVariant()
                                     .toLongLong();
        if (managerId > 0)
            managerIds.insert(managerId);
    }
    for (qint64 managerId : managerIds)
        user.managerIds.append(managerId);

    const QJsonArray attributes = object.value(QStringLiteral("attributes")).toArray();
    for (const QJsonValue &value : attributes) {
        if (!value.isObject())
            continue;
        const QJsonObject attribute = value.toObject();
        QString key = attribute.value(QStringLiteral("attributeAlias")).toString();
        if (key.isEmpty())
            key = attribute.value(QStringLiteral("attributeName")).toString();

        QJsonValue attributeValue = attribute.value(QStringLiteral("value"));
        if (attributeValue.isUndefined() || attributeValue.isNull())
            attributeValue = attribute.value(QStringLiteral("valueId"));
        const QString text = textValue(attributeValue);

        if (key == QLatin1String("city"))
            user.city = text;
        else if (key == QLatin1String("birthday"))
            user.birthday = text;
        else if (key == QLatin1String("sex"))
            user.sex = text;

        QVariantMap parsed;
        parsed.insert(QStringLiteral("id"),
                      attribute.value(QStringLiteral("attributeId")).toVariant().toLongLong());
        parsed.insert(QStringLiteral("alias"), attribute.value(QStringLiteral("attributeAlias")).toString());
        parsed.insert(QStringLiteral("name"), attribute.value(QStringLiteral("attributeName")).toString());
        parsed.insert(QStringLiteral("type"), attribute.value(QStringLiteral("attributeType")).toString());
        if (attribute.value(QStringLiteral("value")).isString()
            || attribute.value(QStringLiteral("value")).isDouble()
            || attribute.value(QStringLiteral("value")).isBool()) {
            parsed.insert(QStringLiteral("value"), text);
        }
        if (attribute.value(QStringLiteral("valueId")).isDouble())
            parsed.insert(QStringLiteral("valueId"), attribute.value(QStringLiteral("valueId")).toInt());

        QVariantList selectedValues;
        const QJsonArray values = attribute.value(QStringLiteral("values")).toArray();
        for (const QJsonValue &selected : values) {
            if (!selected.isObject())
                continue;
            const QJsonObject item = selected.toObject();
            QVariantMap selectedMap;
            selectedMap.insert(QStringLiteral("id"), item.value(QStringLiteral("id")).toVariant().toLongLong());
            selectedMap.insert(QStringLiteral("name"), item.value(QStringLiteral("name")).toString());
            selectedValues.append(selectedMap);
        }
        if (!selectedValues.isEmpty())
            parsed.insert(QStringLiteral("values"), selectedValues);

        QVariantList selectedIds;
        const QJsonArray valueIds = attribute.value(QStringLiteral("valueIds")).toArray();
        for (const QJsonValue &selectedId : valueIds)
            selectedIds.append(selectedId.toVariant().toLongLong());
        if (!selectedIds.isEmpty())
            parsed.insert(QStringLiteral("valueIds"), selectedIds);

        user.attributes.append(parsed);
    }

    const QJsonArray filials = object.value(QStringLiteral("filials")).toArray();
    for (const QJsonValue &value : filials) {
        const qint64 id = value.toVariant().toLongLong();
        if (id > 0)
            user.filialIds.append(id);
    }

    const QJsonObject links = object.value(QStringLiteral("links")).toObject();
    if (!links.isEmpty())
        user.links = links.toVariantMap();

    return user;
}

ManagerRow CrmClient::parseManager(const QJsonObject &object)
{
    ManagerRow manager;
    manager.id = object.value(QStringLiteral("id")).toVariant().toLongLong();
    manager.createdAt = parseIsoDateTime(object.value(QStringLiteral("createdAt")).toString());
    manager.name = object.value(QStringLiteral("name")).toString();
    return manager;
}

UserCommentRow CrmClient::parseComment(const QJsonObject &object)
{
    UserCommentRow comment;
    comment.id = object.value(QStringLiteral("id")).toVariant().toLongLong();
    comment.userId = object.value(QStringLiteral("userId")).toVariant().toLongLong();
    comment.managerId = object.value(QStringLiteral("managerId")).toVariant().toLongLong();
    comment.comment = object.value(QStringLiteral("comment")).toString();
    comment.showToUser = object.value(QStringLiteral("showToUser")).toBool(true);
    comment.createdAt = parseIsoDateTime(object.value(QStringLiteral("createdAt")).toString());
    comment.updatedAt = parseIsoDateTime(object.value(QStringLiteral("updatedAt")).toString());
    return comment;
}

bool CrmClient::fetchUsers(const QDateTime &since,
                           QVector<UserRow> *users,
                           QString *error,
                           const ProgressFn &progress)
{
    if (!users)
        return false;

    QList<QPair<QString, QString>> extra;
    if (since.isValid()) {
        extra.append(qMakePair(QStringLiteral("updatedAt"), toIsoDateTime(since)));
        extra.append(qMakePair(QStringLiteral("updatedAt"),
                               toIsoDateTime(QDateTime::currentDateTimeUtc())));
    }

    int loaded = 0;
    return fetchPages(
        config_.usersUrl,
        {QStringLiteral("users"), QStringLiteral("data"), QStringLiteral("items")},
        extra,
        QStringLiteral("Загрузка пользователей"),
        [users](const QJsonObject &object) {
            const UserRow user = parseUser(object);
            if (user.id > 0)
                users->append(user);
        },
        error,
        progress,
        &loaded);
}

bool CrmClient::fetchManagers(QVector<ManagerRow> *managers,
                              QString *error,
                              const ProgressFn &progress)
{
    if (!managers)
        return false;

    int loaded = 0;
    return fetchPages(
        config_.managersUrl,
        {QStringLiteral("managers"), QStringLiteral("data"), QStringLiteral("items")},
        {},
        QStringLiteral("Загрузка волонтёров"),
        [managers](const QJsonObject &object) {
            const ManagerRow manager = parseManager(object);
            if (manager.id > 0)
                managers->append(manager);
        },
        error,
        progress,
        &loaded);
}

bool CrmClient::fetchReference(const QString &path,
                               QVector<ReferenceRow> *rows,
                               QString *error)
{
    if (!rows)
        return false;

    const Response response = perform(QByteArrayLiteral("GET"),
                                      withParams(config_.companyApi + path, {}),
                                      nullptr,
                                      true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }

    const QJsonArray items = extractItems(response.json,
                                          {QStringLiteral("items"), QStringLiteral("data")});
    for (const QJsonValue &value : items) {
        if (!value.isObject())
            continue;
        const QJsonObject object = value.toObject();
        ReferenceRow row;
        row.id = object.value(QStringLiteral("id")).toVariant().toLongLong();
        row.name = object.value(QStringLiteral("name")).toString();
        if (row.id > 0)
            rows->append(row);
    }
    return true;
}

bool CrmClient::createUser(const UserWriteData &data, UserRow *created, QString *error)
{
    if (!created)
        return false;

    const QJsonDocument body(userPayload(data));
    const Response response = perform(QByteArrayLiteral("POST"),
                                      QUrl(config_.usersUrl), &body, true, false);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }

    const UserRow user = parseUser(response.json.object());
    if (user.id <= 0) {
        if (error)
            *error = QStringLiteral("CRM не вернула данные созданного участника.");
        return false;
    }

    *created = user;
    return true;
}

bool CrmClient::updateUser(qint64 id, const UserWriteData &data, QString *error)
{
    if (id <= 0)
        return false;

    const QJsonDocument body(userPayload(data));
    const Response response = perform(QByteArrayLiteral("PATCH"),
                                      userUrl(config_.usersUrl, id), &body, true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }

    if (data.hasField(QStringLiteral("city")) && data.city.trimmed().isEmpty()
        && !clearUserAttribute(id, QStringLiteral("city"), false, error)) {
        return false;
    }
    if (data.hasField(QStringLiteral("birthday")) && !parseIsoDate(data.birthday).isValid()
        && !clearUserAttribute(id, QStringLiteral("birthday"), false, error)) {
        return false;
    }
    if (data.hasField(QStringLiteral("sex"))
        && data.sex != QLatin1String("1") && data.sex != QLatin1String("2")
        && !clearUserAttribute(id, QStringLiteral("sex"), true, error)) {
        return false;
    }
    return true;
}

bool CrmClient::clearUserAttribute(qint64 id, const QString &alias, bool select,
                                   QString *error)
{
    if (id <= 0 || alias.isEmpty())
        return false;

    QUrl url = userUrl(config_.usersUrl, id);
    url.setPath(url.path() + QStringLiteral("/attribute/") + alias);

    QJsonObject payload;
    if (select)
        payload.insert(QStringLiteral("valueId"), QJsonValue::Null);
    else
        payload.insert(QStringLiteral("value"), QJsonValue::Null);

    const QJsonDocument body(payload);
    const Response response = perform(QByteArrayLiteral("POST"), url, &body, true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }
    return true;
}

bool CrmClient::deleteUser(qint64 id, QString *error)
{
    if (id <= 0)
        return false;

    const Response response = perform(QByteArrayLiteral("DELETE"),
                                      userUrl(config_.usersUrl, id), nullptr, true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }
    return true;
}

bool CrmClient::fetchUserComments(qint64 userId, QVector<UserCommentRow> *comments,
                                  QString *error)
{
    if (!comments || userId <= 0)
        return false;

    int loaded = 0;
    return fetchPages(
        config_.companyApi + QStringLiteral("/userComments"),
        {QStringLiteral("userComments")},
        {qMakePair(QStringLiteral("userId"), QString::number(userId))},
        QStringLiteral("comments"),
        [comments](const QJsonObject &object) {
            comments->append(parseComment(object));
        },
        error, {}, &loaded);
}

bool CrmClient::createUserComment(qint64 userId, const QString &body, bool showToUser,
                                  UserCommentRow *created, QString *error)
{
    if (!created || userId <= 0)
        return false;

    QJsonObject payload;
    payload.insert(QStringLiteral("userId"), userId);
    payload.insert(QStringLiteral("comment"), body.trimmed());
    payload.insert(QStringLiteral("showToUser"), showToUser);
    const QJsonDocument document(payload);

    const Response response = perform(
        QByteArrayLiteral("POST"),
        QUrl(config_.companyApi + QStringLiteral("/userComments")), &document, true, false);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }

    *created = parseComment(response.json.object());
    if (created->id <= 0) {
        if (error)
            *error = QStringLiteral("CRM не вернула данные комментария.");
        return false;
    }
    return true;
}

bool CrmClient::updateUserComment(qint64 commentId, const QString &body, bool showToUser,
                                  UserCommentRow *updated, QString *error)
{
    if (!updated || commentId <= 0)
        return false;

    QJsonObject payload;
    payload.insert(QStringLiteral("comment"), body.trimmed());
    payload.insert(QStringLiteral("showToUser"), showToUser);
    const QJsonDocument document(payload);

    const Response response = perform(
        QByteArrayLiteral("POST"),
        QUrl(config_.companyApi + QStringLiteral("/userComments/")
              + QString::number(commentId)),
        &document, true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }

    *updated = parseComment(response.json.object());
    return true;
}

bool CrmClient::deleteUserComment(qint64 commentId, QString *error)
{
    if (commentId <= 0)
        return false;

    const Response response = perform(
        QByteArrayLiteral("DELETE"),
        QUrl(config_.companyApi + QStringLiteral("/userComments/")
              + QString::number(commentId)),
        nullptr, true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }
    return true;
}

bool CrmClient::setUserTags(qint64 id, const QVector<qint64> &tagIds, QString *error)
{
    if (id <= 0)
        return false;

    QUrl url = userUrl(config_.usersUrl, id);
    url.setPath(url.path() + QStringLiteral("/tags"));

    QJsonArray tags;
    for (qint64 tagId : tagIds) {
        if (tagId > 0)
            tags.append(tagId);
    }

    QJsonObject payload;
    payload.insert(QStringLiteral("tags"), tags);
    const QJsonDocument body(payload);

    const Response response = perform(QByteArrayLiteral("POST"), url, &body, true);
    if (!response.ok) {
        if (error)
            *error = response.error;
        return false;
    }
    return true;
}
