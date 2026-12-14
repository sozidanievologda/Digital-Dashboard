#include "controller.h"
#include "logging.h"
#include "models.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QVector>

#include <functional>
#include <iostream>
#include <string>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

namespace {

const QStringList &supportedProtocolVersions()
{
    static const QStringList versions = {
        QStringLiteral("2025-06-18"),
        QStringLiteral("2025-03-26"),
        QStringLiteral("2024-11-05"),
    };
    return versions;
}

QString negotiateProtocolVersion(const QString &requested)
{
    const QStringList &versions = supportedProtocolVersions();
    return versions.contains(requested) ? requested : versions.first();
}

QString toolText(const QJsonObject &payload)
{
    return QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Indented));
}

QJsonObject toolContent(const QString &text)
{
    QJsonObject content;
    content.insert(QStringLiteral("type"), QStringLiteral("text"));
    content.insert(QStringLiteral("text"), text);
    return content;
}

QJsonObject toolSuccess(const QJsonObject &payload)
{
    QJsonArray content;
    content.append(toolContent(toolText(payload)));
    QJsonObject result;
    result.insert(QStringLiteral("content"), content);
    result.insert(QStringLiteral("isError"), false);
    return result;
}

QJsonObject toolError(const QString &message)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("error"), message);
    QJsonArray content;
    content.append(toolContent(toolText(payload)));
    QJsonObject result;
    result.insert(QStringLiteral("content"), content);
    result.insert(QStringLiteral("isError"), true);
    return result;
}

QJsonObject rpcError(const QJsonValue &id, int code, const QString &message)
{
    QJsonObject error;
    error.insert(QStringLiteral("code"), code);
    error.insert(QStringLiteral("message"), message);
    QJsonObject response;
    response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    response.insert(QStringLiteral("id"), id);
    response.insert(QStringLiteral("error"), error);
    return response;
}

QJsonObject rpcResult(const QJsonValue &id, const QJsonObject &result)
{
    QJsonObject response;
    response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    response.insert(QStringLiteral("id"), id);
    response.insert(QStringLiteral("result"), result);
    return response;
}

QJsonObject property(const QString &type, const QString &description)
{
    QJsonObject value;
    value.insert(QStringLiteral("type"), type);
    value.insert(QStringLiteral("description"), description);
    return value;
}

QJsonObject arrayProperty(const QString &itemType, const QString &description)
{
    QJsonObject value = property(QStringLiteral("array"), description);
    QJsonObject items;
    items.insert(QStringLiteral("type"), itemType);
    value.insert(QStringLiteral("items"), items);
    return value;
}

QJsonObject enumProperty(const QString &description, const QStringList &values)
{
    QJsonObject value = property(QStringLiteral("string"), description);
    value.insert(QStringLiteral("enum"), QJsonArray::fromStringList(values));
    return value;
}

QJsonObject participantFiltersSchema()
{
    QJsonObject properties;
    properties.insert(QStringLiteral("city"), property(
        QStringLiteral("string"), QStringLiteral("Город, точное совпадение")));
    properties.insert(QStringLiteral("age"), enumProperty(
        QStringLiteral("Возрастная группа"),
        {QStringLiteral("all"), QStringLiteral("under18"), QStringLiteral("18-24"),
         QStringLiteral("25-34"), QStringLiteral("35-44"), QStringLiteral("45-54"),
         QStringLiteral("55-64"), QStringLiteral("65+"), QStringLiteral("unknown")}));
    properties.insert(QStringLiteral("sex"), enumProperty(
        QStringLiteral("Пол"),
        {QStringLiteral("all"), QStringLiteral("male"), QStringLiteral("female"),
         QStringLiteral("unknown")}));
    properties.insert(QStringLiteral("status"), property(
        QStringLiteral("string"), QStringLiteral("Статус клиента CRM, точное совпадение")));
    properties.insert(QStringLiteral("source"), property(
        QStringLiteral("string"), QStringLiteral("Источник, точное совпадение")));
    properties.insert(QStringLiteral("contacts"), enumProperty(
        QStringLiteral("Наличие контактов"),
        {QStringLiteral("all"), QStringLiteral("yes"), QStringLiteral("no")}));
    properties.insert(QStringLiteral("notes"), enumProperty(
        QStringLiteral("Наличие локальных заметок"),
        {QStringLiteral("all"), QStringLiteral("yes"), QStringLiteral("no")}));
    properties.insert(QStringLiteral("created"), property(
        QStringLiteral("string"),
        QStringLiteral("Создан за последние N дней (положительное число) или all")));
    properties.insert(QStringLiteral("work"), enumProperty(
        QStringLiteral("Отметка «в работе»"),
        {QStringLiteral("all"), QStringLiteral("yes"), QStringLiteral("no")}));

    QJsonObject schema;
    schema.insert(QStringLiteral("type"), QStringLiteral("object"));
    schema.insert(QStringLiteral("properties"), properties);
    return schema;
}

QJsonObject participantProperties()
{
    QJsonObject properties;
    properties.insert(QStringLiteral("name"), property(QStringLiteral("string"),
                                                       QStringLiteral("ФИО участника")));
    properties.insert(QStringLiteral("phone"), property(QStringLiteral("string"),
                                                        QStringLiteral("Телефон")));
    properties.insert(QStringLiteral("email"), property(QStringLiteral("string"),
                                                        QStringLiteral("Email")));
    properties.insert(QStringLiteral("city"), property(QStringLiteral("string"),
                                                       QStringLiteral("Город")));
    properties.insert(QStringLiteral("birthday"), property(QStringLiteral("string"),
                                                           QStringLiteral("Дата рождения в формате YYYY-MM-DD")));
    properties.insert(QStringLiteral("sex"), property(QStringLiteral("string"),
                                                      QStringLiteral("Пол: 0 — не указан, 1 — мужской, 2 — женский")));
    properties.insert(QStringLiteral("clientStateId"), property(QStringLiteral("integer"),
                                                                QStringLiteral("ID статуса клиента CRM")));
    properties.insert(QStringLiteral("advSourceId"), property(QStringLiteral("integer"),
                                                              QStringLiteral("ID источника CRM")));
    return properties;
}

QJsonObject schema(const QJsonObject &properties, const QStringList &required = {})
{
    QJsonObject result;
    result.insert(QStringLiteral("type"), QStringLiteral("object"));
    result.insert(QStringLiteral("properties"), properties);
    if (!required.isEmpty())
        result.insert(QStringLiteral("required"), QJsonArray::fromStringList(required));
    return result;
}

QJsonObject toolDefinition(const QString &name, const QString &description,
                           const QJsonObject &inputSchema)
{
    QJsonObject tool;
    tool.insert(QStringLiteral("name"), name);
    tool.insert(QStringLiteral("description"), description);
    tool.insert(QStringLiteral("inputSchema"), inputSchema);
    return tool;
}

QJsonArray toolDefinitions()
{
    QJsonArray tools;

    QJsonObject searchProps;
    searchProps.insert(QStringLiteral("query"), property(QStringLiteral("string"),
                                                         QStringLiteral("Поиск по ФИО, телефону, email, городу и тегам")));
    searchProps.insert(QStringLiteral("all_users"), property(QStringLiteral("boolean"),
                                                             QStringLiteral("Искать по всей CRM, а не только по проекту")));
    searchProps.insert(QStringLiteral("filters"), participantFiltersSchema());
    searchProps.insert(QStringLiteral("sort_key"), property(QStringLiteral("string"),
                                                            QStringLiteral("Сортировка: relevance, name, city, age, sex, status, advSource, tags, notes, isProject, inWork, createdAt")));
    searchProps.insert(QStringLiteral("ascending"), property(QStringLiteral("boolean"),
                                                             QStringLiteral("Направление сортировки")));
    searchProps.insert(QStringLiteral("limit"), property(QStringLiteral("integer"),
                                                         QStringLiteral("Максимум строк, от 1 до 200")));
    tools.append(toolDefinition(QStringLiteral("search_participants"),
                                QStringLiteral("Найти участников по поиску и фильтрам"),
                                schema(searchProps)));

    QJsonObject idProps;
    idProps.insert(QStringLiteral("id"), property(QStringLiteral("integer"),
                                                  QStringLiteral("ID участника")));
    tools.append(toolDefinition(QStringLiteral("get_participant"),
                                QStringLiteral("Получить полную карточку участника: контакты, профиль, атрибуты, филиалы, связи, теги и заметки"),
                                schema(idProps, {QStringLiteral("id")})));

    tools.append(toolDefinition(QStringLiteral("get_dashboard"),
                                QStringLiteral("Получить метрики дашборда и активности проекта"),
                                schema({})));
    tools.append(toolDefinition(QStringLiteral("list_crm_tags"),
                                QStringLiteral("Получить все теги CRM"),
                                schema({})));
    tools.append(toolDefinition(QStringLiteral("list_activity_tags"),
                                QStringLiteral("Получить активности проекта и их выбранное состояние"),
                                schema({})));

    QJsonObject historyProps;
    historyProps.insert(QStringLiteral("period"), property(QStringLiteral("string"),
                                                           QStringLiteral("Период: 7d, 30d, 90d, 12m, all")));
    historyProps.insert(QStringLiteral("group"), property(QStringLiteral("string"),
                                                          QStringLiteral("Группировка: day или month")));
    historyProps.insert(QStringLiteral("start"), property(QStringLiteral("string"),
                                                          QStringLiteral("Начало диапазона YYYY-MM-DD")));
    historyProps.insert(QStringLiteral("end"), property(QStringLiteral("string"),
                                                        QStringLiteral("Конец диапазона YYYY-MM-DD")));
    tools.append(toolDefinition(QStringLiteral("get_history"),
                                QStringLiteral("Получить историю проекта"),
                                schema(historyProps)));

    QJsonObject createProps = participantProperties();
    tools.append(toolDefinition(QStringLiteral("create_participant"),
                                QStringLiteral("Создать участника в CRM"),
                                schema(createProps, {QStringLiteral("name")})));

    QJsonObject updateProps = participantProperties();
    updateProps.insert(QStringLiteral("id"), property(QStringLiteral("integer"),
                                                      QStringLiteral("ID участника")));
    tools.append(toolDefinition(QStringLiteral("update_participant"),
                                QStringLiteral("Изменить участника в CRM. Поля, которые не переданы, сохраняют текущие значения"),
                                schema(updateProps, {QStringLiteral("id"), QStringLiteral("name")})));

    tools.append(toolDefinition(QStringLiteral("delete_participant"),
                                QStringLiteral("Удалить участника из CRM и локальной базы"),
                                schema(idProps, {QStringLiteral("id")})));

    QJsonObject tagProps = idProps;
    tagProps.insert(QStringLiteral("tag_ids"), arrayProperty(
        QStringLiteral("integer"), QStringLiteral("Полный новый набор ID тегов CRM")));
    tools.append(toolDefinition(QStringLiteral("set_participant_crm_tags"),
                                QStringLiteral("Заменить теги CRM у участника"),
                                schema(tagProps, {QStringLiteral("id"), QStringLiteral("tag_ids")})));

    QJsonObject workProps = idProps;
    workProps.insert(QStringLiteral("in_work"), property(QStringLiteral("boolean"),
                                                         QStringLiteral("Отметить или снять «в работе»")));
    tools.append(toolDefinition(QStringLiteral("set_participant_in_work"),
                                QStringLiteral("Поставить или снять локальную отметку «в работе»"),
                                schema(workProps, {QStringLiteral("id"), QStringLiteral("in_work")})));

    QJsonObject commentProps = idProps;
    commentProps.insert(QStringLiteral("body"), property(QStringLiteral("string"),
                                                         QStringLiteral("Текст комментария, до 1000 символов")));
    commentProps.insert(QStringLiteral("show_to_user"), property(QStringLiteral("boolean"),
                                                                 QStringLiteral("Виден ученику")));
    tools.append(toolDefinition(QStringLiteral("add_participant_comment"),
                                QStringLiteral("Добавить комментарий CRM к участнику"),
                                schema(commentProps, {QStringLiteral("id"), QStringLiteral("body")})));

    QJsonObject commentUpdateProps = commentProps;
    commentUpdateProps.insert(QStringLiteral("comment_id"), property(QStringLiteral("integer"),
                                                                     QStringLiteral("ID комментария CRM")));
    tools.append(toolDefinition(QStringLiteral("update_participant_comment"),
                                QStringLiteral("Изменить комментарий CRM"),
                                schema(commentUpdateProps,
                                       {QStringLiteral("comment_id"), QStringLiteral("id"),
                                        QStringLiteral("body")})));

    QJsonObject commentDeleteProps;
    commentDeleteProps.insert(QStringLiteral("comment_id"), property(QStringLiteral("integer"),
                                                                     QStringLiteral("ID комментария CRM")));
    commentDeleteProps.insert(QStringLiteral("id"), property(QStringLiteral("integer"),
                                                             QStringLiteral("ID участника")));
    tools.append(toolDefinition(QStringLiteral("delete_participant_comment"),
                                QStringLiteral("Удалить комментарий CRM"),
                                schema(commentDeleteProps,
                                       {QStringLiteral("comment_id"), QStringLiteral("id")})));

    tools.append(toolDefinition(QStringLiteral("list_participant_comments"),
                                QStringLiteral("Загрузить комментарии CRM участника"),
                                schema(idProps, {QStringLiteral("id")})));

    QJsonObject noteProps;
    noteProps.insert(QStringLiteral("id"), property(QStringLiteral("integer"),
                                                    QStringLiteral("ID участника")));
    noteProps.insert(QStringLiteral("body"), property(QStringLiteral("string"),
                                                      QStringLiteral("Текст локальной заметки")));
    tools.append(toolDefinition(QStringLiteral("add_local_note"),
                                QStringLiteral("Добавить локальную заметку"),
                                schema(noteProps, {QStringLiteral("id"), QStringLiteral("body")})));

    QJsonObject noteUpdateProps;
    noteUpdateProps.insert(QStringLiteral("note_id"), property(QStringLiteral("integer"),
                                                               QStringLiteral("ID локальной заметки")));
    noteUpdateProps.insert(QStringLiteral("body"), property(QStringLiteral("string"),
                                                            QStringLiteral("Новый текст заметки")));
    tools.append(toolDefinition(QStringLiteral("update_local_note"),
                                QStringLiteral("Изменить локальную заметку"),
                                schema(noteUpdateProps,
                                       {QStringLiteral("note_id"), QStringLiteral("body")})));

    QJsonObject noteDeleteProps;
    noteDeleteProps.insert(QStringLiteral("note_id"), property(QStringLiteral("integer"),
                                                               QStringLiteral("ID локальной заметки")));
    tools.append(toolDefinition(QStringLiteral("delete_local_note"),
                                QStringLiteral("Удалить локальную заметку"),
                                schema(noteDeleteProps, {QStringLiteral("note_id")})));

    QJsonObject syncProps;
    syncProps.insert(QStringLiteral("force_full"), property(QStringLiteral("boolean"),
                                                            QStringLiteral("Выполнить полную синхронизацию")));
    tools.append(toolDefinition(QStringLiteral("sync_crm"),
                                QStringLiteral("Синхронизировать данные из CRM"),
                                schema(syncProps)));

    return tools;
}

QString stringArg(const QJsonObject &arguments, const QString &key,
                  const QString &fallback = {})
{
    const QJsonValue value = arguments.value(key);
    if (value.isUndefined() || value.isNull())
        return fallback;
    if (value.isString())
        return value.toString();
    if (value.isDouble() || value.isBool())
        return value.toVariant().toString();
    return fallback;
}

int intArg(const QJsonObject &arguments, const QString &key, int fallback = -1)
{
    const QJsonValue value = arguments.value(key);
    if (value.isUndefined() || value.isNull())
        return fallback;
    bool ok = false;
    const int result = value.toVariant().toInt(&ok);
    return ok ? result : fallback;
}

qint64 idArg(const QJsonObject &arguments, const QString &key)
{
    return arguments.value(key).toVariant().toLongLong();
}

QJsonObject objectArg(const QJsonObject &arguments, const QString &key)
{
    return arguments.value(key).toObject();
}

QVariantMap participantValues(const QJsonObject &arguments, bool withDefaults)
{
    QVariantMap values;
    for (const QString &key : {QStringLiteral("name"), QStringLiteral("phone"),
                               QStringLiteral("email"), QStringLiteral("city"),
                               QStringLiteral("birthday"), QStringLiteral("sex")}) {
        if (arguments.contains(key))
            values.insert(key, stringArg(arguments, key));
        else if (withDefaults)
            values.insert(key, QString());
    }
    for (const QString &key : {QStringLiteral("clientStateId"),
                               QStringLiteral("advSourceId")}) {
        if (arguments.contains(key))
            values.insert(key, intArg(arguments, key));
        else if (withDefaults)
            values.insert(key, -1);
    }
    return values;
}

QString filterText(const QJsonValue &value)
{
    if (value.isString())
        return value.toString().trimmed();
    if (value.isDouble())
        return QString::number(value.toVariant().toLongLong());
    if (value.isBool())
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return {};
}

QString validateFilters(const QJsonObject &filters)
{
    struct Rule
    {
        const char *key;
        QStringList allowed;
    };
    const QVector<Rule> rules = {
        {"sex", {QStringLiteral("all"), QStringLiteral("male"), QStringLiteral("female"),
                 QStringLiteral("unknown")}},
        {"age", {QStringLiteral("all"), QStringLiteral("under18"), QStringLiteral("18-24"),
                 QStringLiteral("25-34"), QStringLiteral("35-44"), QStringLiteral("45-54"),
                 QStringLiteral("55-64"), QStringLiteral("65+"),
                 QStringLiteral("unknown")}},
        {"contacts", {QStringLiteral("all"), QStringLiteral("yes"), QStringLiteral("no")}},
        {"notes", {QStringLiteral("all"), QStringLiteral("yes"), QStringLiteral("no")}},
        {"work", {QStringLiteral("all"), QStringLiteral("yes"), QStringLiteral("no")}},
    };

    for (const Rule &rule : rules) {
        const QString key = QString::fromLatin1(rule.key);
        if (!filters.contains(key))
            continue;
        const QString raw = filterText(filters.value(key));
        const QString value = raw.toLower();
        if (value.isEmpty() || rule.allowed.contains(value))
            continue;
        return QStringLiteral("Недопустимое значение filters.%1: «%2». Допустимо: %3.")
            .arg(key, raw, rule.allowed.join(QStringLiteral(", ")));
    }

    if (filters.contains(QStringLiteral("created"))) {
        const QString raw = filterText(filters.value(QStringLiteral("created")));
        if (!raw.isEmpty() && raw.toLower() != QLatin1String("all")) {
            bool ok = false;
            const int days = raw.toInt(&ok);
            if (!ok || days <= 0)
                return QStringLiteral("filters.created должен быть положительным числом дней или all.");
        }
    }
    return {};
}

QVariantMap normalizedFilters(const QJsonObject &filters)
{
    QVariantMap result;
    for (auto it = filters.begin(); it != filters.end(); ++it) {
        QString value = filterText(it.value());
        if (it.key() == QLatin1String("sex") || it.key() == QLatin1String("age")
            || it.key() == QLatin1String("contacts") || it.key() == QLatin1String("notes")
            || it.key() == QLatin1String("work") || it.key() == QLatin1String("created")) {
            value = value.toLower();
        }
        result.insert(it.key(), value);
    }
    return result;
}

QSet<qint64> knownTagIds(const DashboardController &controller)
{
    QSet<qint64> ids;
    const QVariantList tags = controller.crmTags();
    for (const QVariant &tag : tags) {
        const qint64 id = tag.toMap().value(QStringLiteral("id")).toLongLong();
        if (id > 0)
            ids.insert(id);
    }
    return ids;
}

QJsonObject variantMapToJson(const QVariantMap &map)
{
    return QJsonObject::fromVariantMap(map);
}

}

class McpServer
{
public:
    explicit McpServer(DashboardController &controller)
        : controller_(controller)
    {
    }

    int run();

private:
    QJsonObject handle(const QJsonObject &request);
    QJsonObject callTool(const QString &name, const QJsonObject &arguments);
    bool waitParticipantMutation(const QString &operation, qint64 expectedId,
                                 const std::function<void()> &start, QJsonObject *result);
    bool waitCommentMutation(qint64 userId, const std::function<void()> &start,
                             QJsonObject *result, qint64 *commentId);
    bool waitComments(qint64 userId, const std::function<void()> &start,
                      QJsonArray *comments, QString *error);
    bool waitSync(bool forceFull, QJsonObject *result);

    DashboardController &controller_;
};

int McpServer::run()
{
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty())
            continue;

        QJsonParseError parseError;
        const QJsonDocument requestDocument = QJsonDocument::fromJson(
            QByteArray::fromStdString(line), &parseError);
        if (parseError.error != QJsonParseError::NoError || !requestDocument.isObject()) {
            const QJsonObject error = rpcError(QJsonValue(), -32700,
                                               QStringLiteral("Некорректный JSON"));
            const QByteArray payload = QJsonDocument(error).toJson(QJsonDocument::Compact);
            std::cout.write(payload.constData(), payload.size());
            std::cout.put('\n');
            std::cout.flush();
            continue;
        }

        const QJsonObject response = handle(requestDocument.object());
        if (response.isEmpty())
            continue;

        const QByteArray payload = QJsonDocument(response).toJson(QJsonDocument::Compact);
        std::cout.write(payload.constData(), payload.size());
        std::cout.put('\n');
        std::cout.flush();
    }
    return 0;
}

QJsonObject McpServer::handle(const QJsonObject &request)
{
    const QString method = request.value(QStringLiteral("method")).toString();
    const QJsonValue id = request.value(QStringLiteral("id"));

    // JSON-RPC 2.0: requests without an "id" are notifications, they must not be answered.
    if (!request.contains(QStringLiteral("id")))
        return {};

    if (method == QLatin1String("initialize")) {
        const QString requested = request.value(QStringLiteral("params")).toObject()
                                      .value(QStringLiteral("protocolVersion")).toString();
        QJsonObject capabilities;
        capabilities.insert(QStringLiteral("tools"), QJsonObject());
        QJsonObject serverInfo;
        serverInfo.insert(QStringLiteral("name"), QStringLiteral("digital-dashboard"));
        serverInfo.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));
        QJsonObject result;
        result.insert(QStringLiteral("protocolVersion"), negotiateProtocolVersion(requested));
        result.insert(QStringLiteral("capabilities"), capabilities);
        result.insert(QStringLiteral("serverInfo"), serverInfo);
        return rpcResult(id, result);
    }

    if (method == QLatin1String("notifications/initialized"))
        return {};

    if (method == QLatin1String("ping"))
        return rpcResult(id, {});

    if (method == QLatin1String("tools/list")) {
        QJsonObject result;
        result.insert(QStringLiteral("tools"), toolDefinitions());
        return rpcResult(id, result);
    }

    if (method == QLatin1String("tools/call")) {
        const QJsonObject params = request.value(QStringLiteral("params")).toObject();
        const QString name = params.value(QStringLiteral("name")).toString();
        const QJsonObject arguments = params.value(QStringLiteral("arguments")).toObject();
        return rpcResult(id, callTool(name, arguments));
    }

    if (method == QLatin1String("shutdown"))
        return rpcResult(id, {});

    return rpcError(id, -32601, QStringLiteral("Неизвестный метод: %1").arg(method));
}

QJsonObject McpServer::callTool(const QString &name, const QJsonObject &arguments)
{
    if (name == QLatin1String("search_participants")) {
        const QJsonObject filters = objectArg(arguments, QStringLiteral("filters"));
        const QString filterError = validateFilters(filters);
        if (!filterError.isEmpty())
            return toolError(filterError);

        controller_.applySearchAllUsers(
            arguments.value(QStringLiteral("all_users")).toBool(false));
        controller_.setSearch(stringArg(arguments, QStringLiteral("query")));
        controller_.setParticipantFilters(normalizedFilters(filters));
        controller_.setSort(stringArg(arguments, QStringLiteral("sort_key"),
                                      QStringLiteral("relevance")),
                            arguments.value(QStringLiteral("ascending")).toBool(true));

        const int limit = qBound(1, intArg(arguments, QStringLiteral("limit"), 50), 200);
        ParticipantListModel *model = controller_.participantModel();
        QJsonArray rows;
        for (int row = 0; row < model->rowCount() && row < limit; ++row) {
            const QModelIndex index = model->index(row, 0);
            QJsonObject item;
            item.insert(QStringLiteral("id"),
                        model->data(index, ParticipantListModel::IdRole).toLongLong());
            item.insert(QStringLiteral("name"),
                        model->data(index, ParticipantListModel::NameRole).toString());
            item.insert(QStringLiteral("city"),
                        model->data(index, ParticipantListModel::CityRole).toString());
            item.insert(QStringLiteral("age"),
                        model->data(index, ParticipantListModel::AgeRole).toInt());
            item.insert(QStringLiteral("sex"),
                        model->data(index, ParticipantListModel::SexRole).toString());
            item.insert(QStringLiteral("status"),
                        model->data(index, ParticipantListModel::StatusRole).toString());
            item.insert(QStringLiteral("source"),
                        model->data(index, ParticipantListModel::AdvSourceRole).toString());
            item.insert(QStringLiteral("tags"),
                        model->data(index, ParticipantListModel::TagsTextRole).toString());
            item.insert(QStringLiteral("contacts"),
                        model->data(index, ParticipantListModel::ContactTextRole).toString());
            item.insert(QStringLiteral("notesCount"),
                        model->data(index, ParticipantListModel::NotesCountRole).toInt());
            item.insert(QStringLiteral("isProject"),
                        model->data(index, ParticipantListModel::IsProjectRole).toBool());
            item.insert(QStringLiteral("inWork"),
                        model->data(index, ParticipantListModel::InWorkRole).toBool());
            rows.append(item);
        }

        QJsonObject result;
        result.insert(QStringLiteral("total"), controller_.participantTotal());
        result.insert(QStringLiteral("returned"), rows.size());
        result.insert(QStringLiteral("participants"), rows);
        return toolSuccess(result);
    }

    if (name == QLatin1String("get_participant")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        const QVariantMap detail = controller_.participantDetail(id);
        if (detail.isEmpty())
            return toolError(QStringLiteral("Участник не найден."));
        return toolSuccess(variantMapToJson(detail));
    }

    if (name == QLatin1String("get_dashboard")) {
        QJsonObject result;
        result.insert(QStringLiteral("project_users"), controller_.projectUsers());
        result.insert(QStringLiteral("volunteers"), controller_.volunteers());
        result.insert(QStringLiteral("total_users"), controller_.totalUsers());
        result.insert(QStringLiteral("selected_activities"), controller_.selectedTagCount());
        result.insert(QStringLiteral("total_activities"), controller_.totalTagCount());
        result.insert(QStringLiteral("data_status"), controller_.dataStatus());
        result.insert(QStringLiteral("last_updated"), controller_.lastUpdated());
        result.insert(QStringLiteral("last_error"), controller_.lastError());
        result.insert(QStringLiteral("theme"), controller_.theme());
        result.insert(QStringLiteral("api_key_configured"), controller_.apiKeyConfigured());
        return toolSuccess(result);
    }

    if (name == QLatin1String("list_crm_tags")) {
        QJsonObject result;
        result.insert(QStringLiteral("tags"), QJsonArray::fromVariantList(controller_.crmTags()));
        return toolSuccess(result);
    }

    if (name == QLatin1String("list_activity_tags")) {
        TagListModel *model = controller_.tagModel();
        QJsonArray tags;
        for (int row = 0; row < model->rowCount(); ++row) {
            const QModelIndex index = model->index(row, 0);
            QJsonObject item;
            item.insert(QStringLiteral("id"),
                        model->data(index, TagListModel::IdRole).toLongLong());
            item.insert(QStringLiteral("name"),
                        model->data(index, TagListModel::NameRole).toString());
            item.insert(QStringLiteral("users"),
                        model->data(index, TagListModel::UsersRole).toInt());
            item.insert(QStringLiteral("selected"),
                        model->data(index, TagListModel::SelectedRole).toBool());
            tags.append(item);
        }
        QJsonObject result;
        result.insert(QStringLiteral("tags"), tags);
        return toolSuccess(result);
    }

    if (name == QLatin1String("get_history")) {
        QJsonObject result = variantMapToJson(
            controller_.history(stringArg(arguments, QStringLiteral("period"), QStringLiteral("30d")),
                                stringArg(arguments, QStringLiteral("group"), QStringLiteral("day")),
                                stringArg(arguments, QStringLiteral("start")),
                                stringArg(arguments, QStringLiteral("end"))));
        return toolSuccess(result);
    }

    if (name == QLatin1String("create_participant")) {
        const QVariantMap values = participantValues(arguments, true);
        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("create"), 0,
                [this, values]() {
                    controller_.createParticipant(values);
                },
                &result)) {
            return toolError(QStringLiteral("Не удалось создать участника: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("update_participant")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        const QVariantMap values = participantValues(arguments, false);
        if (values.isEmpty())
            return toolError(QStringLiteral("Не переданы поля для обновления участника."));
        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("update"), id,
                [this, id, values]() {
                    controller_.updateParticipant(id, values);
                },
                &result)) {
            return toolError(QStringLiteral("Не удалось изменить участника: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("delete_participant")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("delete"), id,
                [this, id]() { controller_.deleteParticipant(id); },
                &result)) {
            return toolError(QStringLiteral("Не удалось удалить участника: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("set_participant_crm_tags")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        if (!arguments.contains(QStringLiteral("tag_ids"))
            || !arguments.value(QStringLiteral("tag_ids")).isArray()) {
            return toolError(QStringLiteral("Нужен массив tag_ids. Пустой массив снимает все теги."));
        }

        const QSet<qint64> known = knownTagIds(controller_);
        QVariantList tagIds;
        QStringList unknown;
        for (const QJsonValue &tag : arguments.value(QStringLiteral("tag_ids")).toArray()) {
            const qint64 tagId = tag.toVariant().toLongLong();
            if (tagId <= 0)
                return toolError(QStringLiteral("tag_ids должен содержать положительные целые ID."));
            if (!known.contains(tagId))
                unknown.append(QString::number(tagId));
            tagIds.append(tagId);
        }
        if (!unknown.isEmpty()) {
            return toolError(
                QStringLiteral("Неизвестные ID тегов: %1. Проверьте list_crm_tags или выполните sync_crm.")
                    .arg(unknown.join(QStringLiteral(", "))));
        }

        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("tags"), id,
                [this, id, tagIds]() {
                    controller_.setParticipantCrmTags(id, tagIds);
                },
                &result)) {
            return toolError(QStringLiteral("Не удалось обновить теги: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("set_participant_in_work")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        if (!arguments.contains(QStringLiteral("in_work"))
            || !arguments.value(QStringLiteral("in_work")).isBool()) {
            return toolError(QStringLiteral("Нужен boolean in_work."));
        }
        controller_.setParticipantsInWork(
            {QVariant(id)}, arguments.value(QStringLiteral("in_work")).toBool(true));
        QJsonObject result;
        result.insert(QStringLiteral("ok"), true);
        result.insert(QStringLiteral("id"), id);
        result.insert(QStringLiteral("in_work"),
                      arguments.value(QStringLiteral("in_work")).toBool());
        return toolSuccess(result);
    }

    if (name == QLatin1String("list_participant_comments")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        QJsonArray comments;
        QString error;
        if (!waitComments(id, [this, id]() { controller_.loadParticipantComments(id); },
                          &comments, &error)) {
            return toolError(error.isEmpty()
                                 ? QStringLiteral("Не удалось загрузить комментарии.")
                                 : QStringLiteral("Не удалось загрузить комментарии: %1").arg(error));
        }
        QJsonObject result;
        result.insert(QStringLiteral("user_id"), id);
        result.insert(QStringLiteral("comments"), comments);
        return toolSuccess(result);
    }

    if (name == QLatin1String("add_participant_comment")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const QString body = stringArg(arguments, QStringLiteral("body"));
        if (id <= 0 || body.trimmed().isEmpty())
            return toolError(QStringLiteral("Нужны id участника и текст комментария."));
        QJsonObject result;
        qint64 commentId = 0;
        if (!waitCommentMutation(
                id,
                [this, id, body, &arguments]() {
                    controller_.addParticipantComment(
                        id, body, arguments.value(QStringLiteral("show_to_user")).toBool(true));
                },
                &result, &commentId)) {
            return toolError(QStringLiteral("Не удалось добавить комментарий: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        result.insert(QStringLiteral("comment_id"), commentId);
        return toolSuccess(result);
    }

    if (name == QLatin1String("update_participant_comment")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const qint64 commentId = idArg(arguments, QStringLiteral("comment_id"));
        const QString body = stringArg(arguments, QStringLiteral("body"));
        if (id <= 0 || commentId <= 0 || body.trimmed().isEmpty())
            return toolError(QStringLiteral("Нужны id участника, id комментария и текст."));
        QJsonObject result;
        qint64 updatedCommentId = 0;
        if (!waitCommentMutation(
                id,
                [this, id, commentId, body, &arguments]() {
                    controller_.updateParticipantComment(
                        commentId, id, body,
                        arguments.value(QStringLiteral("show_to_user")).toBool(true));
                },
                &result, &updatedCommentId)) {
            return toolError(QStringLiteral("Не удалось изменить комментарий: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        result.insert(QStringLiteral("comment_id"),
                      updatedCommentId > 0 ? updatedCommentId : commentId);
        return toolSuccess(result);
    }

    if (name == QLatin1String("delete_participant_comment")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const qint64 commentId = idArg(arguments, QStringLiteral("comment_id"));
        if (id <= 0 || commentId <= 0)
            return toolError(QStringLiteral("Нужны id участника и id комментария."));
        QJsonObject result;
        qint64 ignored = 0;
        if (!waitCommentMutation(
                id,
                [this, id, commentId]() {
                    controller_.deleteParticipantComment(commentId, id);
                },
                &result, &ignored)) {
            return toolError(QStringLiteral("Не удалось удалить комментарий: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        }
        result.insert(QStringLiteral("comment_id"), commentId);
        return toolSuccess(result);
    }

    if (name == QLatin1String("add_local_note")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const QString body = stringArg(arguments, QStringLiteral("body"));
        if (id <= 0 || body.trimmed().isEmpty())
            return toolError(QStringLiteral("Нужны id участника и текст заметки."));
        const qint64 noteId = controller_.addParticipantNoteReturningId(id, body);
        if (noteId <= 0)
            return toolError(QStringLiteral("Не удалось добавить заметку."));
        QJsonObject result;
        result.insert(QStringLiteral("ok"), true);
        result.insert(QStringLiteral("id"), id);
        result.insert(QStringLiteral("note_id"), noteId);
        return toolSuccess(result);
    }

    if (name == QLatin1String("update_local_note")) {
        const qint64 noteId = idArg(arguments, QStringLiteral("note_id"));
        const QString body = stringArg(arguments, QStringLiteral("body"));
        if (noteId <= 0 || body.trimmed().isEmpty())
            return toolError(QStringLiteral("Нужны id заметки и текст."));
        if (!controller_.updateParticipantNote(noteId, body))
            return toolError(QStringLiteral("Не удалось обновить заметку."));
        QJsonObject result;
        result.insert(QStringLiteral("ok"), true);
        return toolSuccess(result);
    }

    if (name == QLatin1String("delete_local_note")) {
        const qint64 noteId = idArg(arguments, QStringLiteral("note_id"));
        if (noteId <= 0)
            return toolError(QStringLiteral("Не указан id заметки."));
        if (!controller_.deleteParticipantNote(noteId))
            return toolError(QStringLiteral("Не удалось удалить заметку."));
        QJsonObject result;
        result.insert(QStringLiteral("ok"), true);
        return toolSuccess(result);
    }

    if (name == QLatin1String("sync_crm")) {
        QJsonObject result;
        if (!waitSync(arguments.value(QStringLiteral("force_full")).toBool(false), &result))
            return toolError(QStringLiteral("Не удалось синхронизировать CRM: %1")
                                 .arg(result.value(QStringLiteral("error")).toString()));
        return toolSuccess(result);
    }

    return toolError(QStringLiteral("Неизвестный инструмент: %1").arg(name));
}

bool McpServer::waitParticipantMutation(const QString &operation, qint64 expectedId,
                                        const std::function<void()> &start,
                                        QJsonObject *result)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool done = false;
    bool ok = false;
    QString message;
    qint64 resultId = expectedId;

    const QMetaObject::Connection connection = QObject::connect(
        &controller_, &DashboardController::participantMutationFinished, &loop,
        [&](bool success, const QString &error, qint64 userId, const QString &kind) {
            if (kind != operation || (expectedId > 0 && userId != expectedId))
                return;
            done = true;
            ok = success;
            message = error;
            resultId = userId;
            loop.quit();
        });
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(180000);

    start();
    if (!done)
        loop.exec();

    QObject::disconnect(connection);
    timeout.stop();

    if (!done) {
        result->insert(QStringLiteral("error"), QStringLiteral("Таймаут операции CRM."));
        return false;
    }
    if (!ok) {
        result->insert(QStringLiteral("error"),
                       message.isEmpty() ? QStringLiteral("Операция CRM завершилась ошибкой.")
                                         : message);
        return false;
    }

    result->insert(QStringLiteral("ok"), true);
    result->insert(QStringLiteral("id"), resultId);
    result->insert(QStringLiteral("message"), message);
    return true;
}

bool McpServer::waitCommentMutation(qint64 userId, const std::function<void()> &start,
                                    QJsonObject *result, qint64 *commentId)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool done = false;
    bool ok = false;
    QString message;
    qint64 resultCommentId = 0;

    const QMetaObject::Connection connection = QObject::connect(
        &controller_, &DashboardController::participantCommentMutationFinished, &loop,
        [&](bool success, const QString &error, qint64 eventUserId, qint64 eventCommentId) {
            if (eventUserId != userId)
                return;
            done = true;
            ok = success;
            message = error;
            resultCommentId = eventCommentId;
            loop.quit();
        });
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(120000);

    start();
    if (!done)
        loop.exec();

    QObject::disconnect(connection);
    timeout.stop();

    if (!done) {
        result->insert(QStringLiteral("error"), QStringLiteral("Таймаут операции с комментарием."));
        return false;
    }
    if (!ok) {
        result->insert(QStringLiteral("error"),
                       message.isEmpty() ? QStringLiteral("Операция с комментарием завершилась ошибкой.")
                                         : message);
        return false;
    }
    result->insert(QStringLiteral("ok"), true);
    result->insert(QStringLiteral("user_id"), userId);
    if (commentId)
        *commentId = resultCommentId;
    return true;
}

bool McpServer::waitComments(qint64 userId, const std::function<void()> &start,
                             QJsonArray *comments, QString *errorOut)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool done = false;
    QString error;
    QVariantList result;

    const QMetaObject::Connection connection = QObject::connect(
        &controller_, &DashboardController::participantCommentsLoaded, &loop,
        [&](qint64 eventUserId, const QVariantList &loaded, const QString &loadError) {
            if (eventUserId != userId)
                return;
            done = true;
            result = loaded;
            error = loadError;
            loop.quit();
        });
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(120000);

    start();
    if (!done)
        loop.exec();

    QObject::disconnect(connection);
    timeout.stop();

    if (!error.isEmpty() && errorOut)
        *errorOut = error;
    if (!done || !error.isEmpty())
        return false;
    *comments = QJsonArray::fromVariantList(result);
    return true;
}

bool McpServer::waitSync(bool forceFull, QJsonObject *result)
{
    if (!controller_.apiKeyConfigured()) {
        result->insert(QStringLiteral("error"),
                       QStringLiteral("Сначала укажите API-ключ CRM в настройках."));
        return false;
    }
    if (controller_.syncing()) {
        result->insert(QStringLiteral("error"),
                       QStringLiteral("Синхронизация уже выполняется."));
        return false;
    }

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool done = false;
    bool ok = false;
    QString message;

    const QMetaObject::Connection connection = QObject::connect(
        &controller_, &DashboardController::syncFinished, &loop,
        [&](bool success, const QString &error) {
            done = true;
            ok = success;
            message = error;
            loop.quit();
        });
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(600000);

    controller_.syncNow(forceFull);
    if (!done)
        loop.exec();

    QObject::disconnect(connection);
    timeout.stop();

    if (!done) {
        result->insert(QStringLiteral("error"), QStringLiteral("Таймаут синхронизации."));
        return false;
    }
    if (!ok) {
        result->insert(QStringLiteral("error"),
                       message.isEmpty() ? QStringLiteral("Синхронизация завершилась ошибкой.")
                                         : message);
        return false;
    }
    result->insert(QStringLiteral("ok"), true);
    result->insert(QStringLiteral("project_users"), controller_.projectUsers());
    result->insert(QStringLiteral("total_users"), controller_.totalUsers());
    result->insert(QStringLiteral("volunteers"), controller_.volunteers());
    return true;
}

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

#ifdef Q_OS_UNIX
    // The MCP server opens the same database and settings as the GUI. Keep any
    // files it creates private even when it is launched by another process.
    umask(0077);
#endif

    QCoreApplication::setOrganizationName(QStringLiteral("DigitalMentor"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("digital-mentor.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DigitalDashboard"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    Logging::install(QStringLiteral("digital-dashboard-mcp.log"));

    QCoreApplication app(argc, argv);
    qInfo().noquote() << "MCP server starting";

    DashboardController controller;
    controller.initialize(false);

    McpServer server(controller);
    return server.run();
}
