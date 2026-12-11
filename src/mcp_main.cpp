#include "controller.h"
#include "models.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSettings>
#include <QTimer>

#include <functional>
#include <iostream>
#include <string>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace {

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

QJsonObject objectProperty(const QString &description)
{
    return property(QStringLiteral("object"), description);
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
    searchProps.insert(QStringLiteral("filters"), objectProperty(
        QStringLiteral("Фильтры: city, age, sex, status, source, contacts, notes, created, work")));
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
                                QStringLiteral("Изменить участника в CRM"),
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
    return arguments.value(key).toString(fallback);
}

qint64 idArg(const QJsonObject &arguments, const QString &key)
{
    return arguments.value(key).toVariant().toLongLong();
}

QJsonObject objectArg(const QJsonObject &arguments, const QString &key)
{
    return arguments.value(key).toObject();
}

QVariantMap participantValues(const QJsonObject &arguments)
{
    QVariantMap values;
    for (const QString &key : {QStringLiteral("name"), QStringLiteral("phone"),
                               QStringLiteral("email"), QStringLiteral("city"),
                               QStringLiteral("birthday"), QStringLiteral("sex")}) {
        values.insert(key, arguments.value(key).toString());
    }
    values.insert(QStringLiteral("clientStateId"),
                  arguments.value(QStringLiteral("clientStateId")).toInt(-1));
    values.insert(QStringLiteral("advSourceId"),
                  arguments.value(QStringLiteral("advSourceId")).toInt(-1));
    return values;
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
                             QJsonObject *result);
    bool waitComments(qint64 userId, const std::function<void()> &start,
                      QJsonArray *comments);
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

    if (method == QLatin1String("initialize")) {
        const QString requested = request.value(QStringLiteral("params")).toObject()
                                      .value(QStringLiteral("protocolVersion")).toString();
        QJsonObject capabilities;
        capabilities.insert(QStringLiteral("tools"), QJsonObject());
        QJsonObject serverInfo;
        serverInfo.insert(QStringLiteral("name"), QStringLiteral("digital-dashboard"));
        serverInfo.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));
        QJsonObject result;
        result.insert(QStringLiteral("protocolVersion"),
                      requested.isEmpty() ? QStringLiteral("2024-11-05") : requested);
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
        controller_.setSearchAllUsers(arguments.value(QStringLiteral("all_users")).toBool(false));
        controller_.setSearch(stringArg(arguments, QStringLiteral("query")));
        controller_.setParticipantFilters(objectArg(arguments, QStringLiteral("filters")).toVariantMap());
        controller_.setSort(stringArg(arguments, QStringLiteral("sort_key"),
                                      QStringLiteral("relevance")),
                            arguments.value(QStringLiteral("ascending")).toBool(true));

        const int limit = qBound(1, arguments.value(QStringLiteral("limit")).toInt(50), 200);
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
        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("create"), 0,
                [this, &arguments]() {
                    controller_.createParticipant(participantValues(arguments));
                },
                &result)) {
            return toolError(result.value(QStringLiteral("error")).toString());
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("update_participant")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("update"), id,
                [this, &arguments, id]() {
                    controller_.updateParticipant(id, participantValues(arguments));
                },
                &result)) {
            return toolError(result.value(QStringLiteral("error")).toString());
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
            return toolError(result.value(QStringLiteral("error")).toString());
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("set_participant_crm_tags")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        const QJsonArray tags = arguments.value(QStringLiteral("tag_ids")).toArray();
        QVariantList tagIds;
        for (const QJsonValue &tag : tags)
            tagIds.append(tag.toVariant());
        QJsonObject result;
        if (!waitParticipantMutation(
                QStringLiteral("tags"), id,
                [this, id, tagIds]() {
                    controller_.setParticipantCrmTags(id, tagIds);
                },
                &result)) {
            return toolError(result.value(QStringLiteral("error")).toString());
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("set_participant_in_work")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        controller_.setParticipantsInWork(
            {QVariant(id)}, arguments.value(QStringLiteral("in_work")).toBool(true));
        QJsonObject result;
        result.insert(QStringLiteral("ok"), true);
        result.insert(QStringLiteral("id"), id);
        return toolSuccess(result);
    }

    if (name == QLatin1String("list_participant_comments")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        if (id <= 0)
            return toolError(QStringLiteral("Не указан id участника."));
        QJsonArray comments;
        if (!waitComments(id, [this, id]() { controller_.loadParticipantComments(id); },
                          &comments)) {
            return toolError(QStringLiteral("Не удалось загрузить комментарии."));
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
        if (!waitCommentMutation(
                id,
                [this, id, body, &arguments]() {
                    controller_.addParticipantComment(
                        id, body, arguments.value(QStringLiteral("show_to_user")).toBool(true));
                },
                &result)) {
            return toolError(result.value(QStringLiteral("error")).toString());
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("update_participant_comment")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const qint64 commentId = idArg(arguments, QStringLiteral("comment_id"));
        const QString body = stringArg(arguments, QStringLiteral("body"));
        if (id <= 0 || commentId <= 0 || body.trimmed().isEmpty())
            return toolError(QStringLiteral("Нужны id участника, id комментария и текст."));
        QJsonObject result;
        if (!waitCommentMutation(
                id,
                [this, id, commentId, body, &arguments]() {
                    controller_.updateParticipantComment(
                        commentId, id, body,
                        arguments.value(QStringLiteral("show_to_user")).toBool(true));
                },
                &result)) {
            return toolError(result.value(QStringLiteral("error")).toString());
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("delete_participant_comment")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const qint64 commentId = idArg(arguments, QStringLiteral("comment_id"));
        if (id <= 0 || commentId <= 0)
            return toolError(QStringLiteral("Нужны id участника и id комментария."));
        QJsonObject result;
        if (!waitCommentMutation(
                id,
                [this, id, commentId]() {
                    controller_.deleteParticipantComment(commentId, id);
                },
                &result)) {
            return toolError(result.value(QStringLiteral("error")).toString());
        }
        return toolSuccess(result);
    }

    if (name == QLatin1String("add_local_note")) {
        const qint64 id = idArg(arguments, QStringLiteral("id"));
        const QString body = stringArg(arguments, QStringLiteral("body"));
        if (id <= 0 || body.trimmed().isEmpty())
            return toolError(QStringLiteral("Нужны id участника и текст заметки."));
        if (!controller_.addParticipantNote(id, body))
            return toolError(QStringLiteral("Не удалось добавить заметку."));
        QJsonObject result;
        result.insert(QStringLiteral("ok"), true);
        result.insert(QStringLiteral("id"), id);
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
            return toolError(result.value(QStringLiteral("error")).toString());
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
                                    QJsonObject *result)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool done = false;
    bool ok = false;
    QString message;

    const QMetaObject::Connection connection = QObject::connect(
        &controller_, &DashboardController::participantCommentMutationFinished, &loop,
        [&](bool success, const QString &error, qint64 eventUserId) {
            if (eventUserId != userId)
                return;
            done = true;
            ok = success;
            message = error;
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
    return true;
}

bool McpServer::waitComments(qint64 userId, const std::function<void()> &start,
                             QJsonArray *comments)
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

    if (!done || !error.isEmpty())
        return false;
    *comments = QJsonArray::fromVariantList(result);
    return true;
}

bool McpServer::waitSync(bool forceFull, QJsonObject *result)
{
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

    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("DigitalMentor"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("digital-mentor.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DigitalDashboard"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QSettings::setDefaultFormat(QSettings::IniFormat);

    DashboardController controller;
    controller.initialize(false);

    McpServer server(controller);
    return server.run();
}
