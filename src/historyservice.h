#pragma once

#include <QString>
#include <QVariantMap>
#include <QVector>

#include <functional>

#include "types.h"

class Database;

class HistoryService
{
public:
    static QVector<SnapshotRow> backfill(const Database &db,
                                         const QString &projectStartDate,
                                         const QDateTime &now);
    static QVariantMap build(const Database &db,
                             const QString &projectStartDate,
                             const QVector<qint64> &selectedIds,
                             const QVector<TagRow> &allTags,
                             const std::function<bool(const QString &)> &isProjectTag,
                             const QString &period,
                             const QString &group,
                             const QString &startText = QString(),
                             const QString &endText = QString());
};
