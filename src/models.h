#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QVector>

#include "types.h"

class TagListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        UsersRole,
        CustomRole,
        SelectedRole,
    };

    explicit TagListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    void setTags(const QVector<TagRow> &tags, const QSet<qint64> &selected);

    QVector<qint64> selectedIds() const;
    QVector<qint64> allIds() const;
    bool allSelected() const;
    int selectedCount() const;
    int totalCount() const;

    void setSelected(qint64 id, bool selected);
    void setAllSelected(bool selected);
    void setSelection(const QSet<qint64> &selected);

private:
    int rowForId(qint64 id) const;

    QVector<TagRow> rows_;
};

class ParticipantListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        CityRole,
        AgeRole,
        AgeGroupRole,
        SexRole,
        StatusRole,
        AdvSourceRole,
        CreateSourceRole,
        TagsRole,
        TagsTextRole,
        ActivitiesCountRole,
        IsProjectRole,
        ContactTextRole,
        NotesCountRole,
        InWorkRole,
    };

    explicit ParticipantListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setParticipants(const QVector<ParticipantRow> &participants);
    void appendParticipants(const QVector<ParticipantRow> &participants);
    void setNoteCount(qint64 id, int count);

private:
    QVector<ParticipantRow> rows_;
};
