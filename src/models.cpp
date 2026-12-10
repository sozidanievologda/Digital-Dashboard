#include "models.h"

TagListModel::TagListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int TagListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

QVariant TagListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size())
        return {};
    const TagRow &row = rows_.at(index.row());
    switch (role) {
    case IdRole:
        return row.id;
    case NameRole:
        return row.name;
    case UsersRole:
        return row.users;
    case CustomRole:
        return row.custom;
    case SelectedRole:
        return row.selected;
    default:
        return {};
    }
}

QHash<int, QByteArray> TagListModel::roleNames() const
{
    return {
        {IdRole, QByteArrayLiteral("tagId")},
        {NameRole, QByteArrayLiteral("name")},
        {UsersRole, QByteArrayLiteral("users")},
        {CustomRole, QByteArrayLiteral("custom")},
        {SelectedRole, QByteArrayLiteral("selected")},
    };
}

bool TagListModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size())
        return false;
    if (role != SelectedRole)
        return false;

    TagRow &row = rows_[index.row()];
    const bool selected = value.toBool();
    if (row.selected == selected)
        return false;
    row.selected = selected;
    emit dataChanged(index, index, {SelectedRole});
    return true;
}

Qt::ItemFlags TagListModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable;
}

void TagListModel::setTags(const QVector<TagRow> &tags, const QSet<qint64> &selected)
{
    beginResetModel();
    rows_ = tags;
    for (TagRow &row : rows_)
        row.selected = selected.contains(row.id);
    endResetModel();
}

QVector<qint64> TagListModel::selectedIds() const
{
    QVector<qint64> ids;
    ids.reserve(rows_.size());
    for (const TagRow &row : rows_) {
        if (row.selected)
            ids.append(row.id);
    }
    return ids;
}

QVector<qint64> TagListModel::allIds() const
{
    QVector<qint64> ids;
    ids.reserve(rows_.size());
    for (const TagRow &row : rows_)
        ids.append(row.id);
    return ids;
}

bool TagListModel::allSelected() const
{
    if (rows_.isEmpty())
        return false;
    for (const TagRow &row : rows_) {
        if (!row.selected)
            return false;
    }
    return true;
}

int TagListModel::selectedCount() const
{
    int count = 0;
    for (const TagRow &row : rows_) {
        if (row.selected)
            ++count;
    }
    return count;
}

int TagListModel::totalCount() const
{
    return rows_.size();
}

int TagListModel::rowForId(qint64 id) const
{
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).id == id)
            return i;
    }
    return -1;
}

void TagListModel::setSelected(qint64 id, bool selected)
{
    const int row = rowForId(id);
    if (row < 0)
        return;
    setData(index(row, 0), selected, SelectedRole);
}

void TagListModel::setAllSelected(bool selected)
{
    if (rows_.isEmpty())
        return;
    for (int i = 0; i < rows_.size(); ++i) {
        rows_[i].selected = selected;
    }
    if (!rows_.isEmpty())
        emit dataChanged(index(0, 0), index(rows_.size() - 1, 0), {SelectedRole});
}

void TagListModel::setSelection(const QSet<qint64> &selected)
{
    for (int i = 0; i < rows_.size(); ++i)
        rows_[i].selected = selected.contains(rows_.at(i).id);
    if (!rows_.isEmpty())
        emit dataChanged(index(0, 0), index(rows_.size() - 1, 0), {SelectedRole});
}

ParticipantListModel::ParticipantListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ParticipantListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

QVariant ParticipantListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size())
        return {};
    const ParticipantRow &row = rows_.at(index.row());
    switch (role) {
    case IdRole:
        return row.id;
    case NameRole:
        return row.name;
    case CityRole:
        return row.city;
    case AgeRole:
        return row.age;
    case AgeGroupRole:
        return row.ageGroup;
    case SexRole:
        return row.sex;
    case StatusRole:
        return row.status;
    case AdvSourceRole:
        return row.advSource;
    case CreateSourceRole:
        return row.createSource;
    case TagsRole:
        return row.tags;
    case TagsTextRole:
        return row.tags.join(QStringLiteral(", "));
    case ActivitiesCountRole:
        return row.projectActivities;
    case IsProjectRole:
        return row.isProject;
    case ContactTextRole:
        return row.contactText;
    case NotesCountRole:
        return row.notesCount;
    case InWorkRole:
        return row.inWork;
    default:
        return {};
    }
}

QHash<int, QByteArray> ParticipantListModel::roleNames() const
{
    return {
        {IdRole, QByteArrayLiteral("participantId")},
        {NameRole, QByteArrayLiteral("name")},
        {CityRole, QByteArrayLiteral("city")},
        {AgeRole, QByteArrayLiteral("age")},
        {AgeGroupRole, QByteArrayLiteral("ageGroup")},
        {SexRole, QByteArrayLiteral("sex")},
        {StatusRole, QByteArrayLiteral("status")},
        {AdvSourceRole, QByteArrayLiteral("advSource")},
        {CreateSourceRole, QByteArrayLiteral("createSource")},
        {TagsRole, QByteArrayLiteral("tags")},
        {TagsTextRole, QByteArrayLiteral("tagsText")},
        {ActivitiesCountRole, QByteArrayLiteral("activitiesCount")},
        {IsProjectRole, QByteArrayLiteral("isProject")},
        {ContactTextRole, QByteArrayLiteral("contactText")},
        {NotesCountRole, QByteArrayLiteral("notesCount")},
        {InWorkRole, QByteArrayLiteral("inWork")},
    };
}

void ParticipantListModel::setParticipants(const QVector<ParticipantRow> &participants)
{
    beginResetModel();
    rows_ = participants;
    endResetModel();
}

void ParticipantListModel::appendParticipants(const QVector<ParticipantRow> &participants)
{
    if (participants.isEmpty())
        return;
    const int first = rows_.size();
    beginInsertRows(QModelIndex(), first, first + participants.size() - 1);
    rows_ += participants;
    endInsertRows();
}

void ParticipantListModel::setNoteCount(qint64 id, int count)
{
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).id != id)
            continue;
        if (rows_.at(i).notesCount == count)
            return;
        rows_[i].notesCount = count;
        emit dataChanged(index(i, 0), index(i, 0), {NotesCountRole});
        return;
    }
}
