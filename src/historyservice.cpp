#include "historyservice.h"

#include "database.h"

#include <QDate>
#include <QHash>
#include <QSet>

namespace {

constexpr int kMaxHistoryDays = 730;

QDate startOfMonth(const QDate &date)
{
    return QDate(date.year(), date.month(), 1);
}

int periodToDays(const QString &period, bool *ok)
{
    if (ok)
        *ok = true;
    if (period == QLatin1String("7d"))
        return 7;
    if (period == QLatin1String("30d"))
        return 30;
    if (period == QLatin1String("90d") || period == QLatin1String("quarter"))
        return 90;
    if (period == QLatin1String("1m"))
        return 30;
    if (period == QLatin1String("3m"))
        return 90;
    if (period == QLatin1String("6m"))
        return 180;
    if (period == QLatin1String("12m"))
        return 365;
    if (ok)
        *ok = false;
    return 0;
}

QVariantMap seriesPoint(const QDate &date, const QVariant &count, bool monthly)
{
    QVariantMap point;
    point.insert(QStringLiteral("date"),
                 monthly ? date.toString(QStringLiteral("yyyy-MM")) : date.toString(Qt::ISODate));
    point.insert(QStringLiteral("count"), count);
    return point;
}

}

QVector<SnapshotRow> HistoryService::backfill(const Database &db,
                                              const QString &projectStartDate,
                                              const QDateTime &now)
{
    QVector<SnapshotRow> rows;

    QDate start = parseIsoDate(projectStartDate);
    if (!start.isValid())
        start = QDate(2025, 2, 1);
    const QDate end = QDate::currentDate().addDays(-1);
    if (!start.isValid() || start > end)
        return rows;

    const QVector<QDate> projectDates = db.projectCreatedDates();
    const QVector<QDate> allDates = db.allUserCreatedDates();
    const QVector<QDate> managerDates = db.managerCreatedDates();

    auto daily = [start, end](const QVector<QDate> &dates) {
        QHash<QDate, int> perDay;
        int baseline = 0;
        for (const QDate &day : dates) {
            if (!day.isValid())
                continue;
            if (day < start)
                ++baseline;
            else if (day <= end)
                perDay[day] += 1;
        }
        return qMakePair(baseline, perDay);
    };

    const auto project = daily(projectDates);
    const auto all = daily(allDates);
    const auto managers = daily(managerDates);

    int projectCurrent = project.first;
    int allCurrent = all.first;
    int managersCurrent = managers.first;

    for (QDate cursor = start; cursor <= end; cursor = cursor.addDays(1)) {
        projectCurrent += project.second.value(cursor, 0);
        allCurrent += all.second.value(cursor, 0);
        managersCurrent += managers.second.value(cursor, 0);

        SnapshotRow row;
        row.date = cursor;
        row.takenAt = now;
        row.projectUsers = projectCurrent;
        row.totalUsers = allCurrent;
        row.volunteers = managersCurrent;
        row.source = QStringLiteral("backfill");
        rows.append(row);
    }
    return rows;
}

QVariantMap HistoryService::build(const Database &db,
                                  const QString &projectStartDate,
                                  const QVector<qint64> &selectedIds,
                                  const QVector<TagRow> &allTags,
                                  const std::function<bool(const QString &)> &isProjectTag,
                                  const QString &period,
                                  const QString &group,
                                  const QString &startText,
                                  const QString &endText)
{
    QVariantMap result;
    result.insert(QStringLiteral("period"), period);
    result.insert(QStringLiteral("group"), group);
    result.insert(QStringLiteral("source"), QStringLiteral("none"));
    result.insert(QStringLiteral("approximate"), false);
    result.insert(QStringLiteral("error"), QString());
    result.insert(QStringLiteral("pensioners"), QVariantList());
    result.insert(QStringLiteral("volunteers"), QVariantList());

    auto fail = [&result](const QString &message) {
        result.insert(QStringLiteral("error"), message);
        return result;
    };

    const bool monthly = group == QLatin1String("month");
    const QString rangeStart = startText.trimmed();
    const QString rangeEnd = endText.trimmed();
    const bool custom = !rangeStart.isEmpty() || !rangeEnd.isEmpty();
    const QDate today = QDate::currentDate();
    QDate start;
    QDate end;

    if (custom) {
        if (rangeStart.isEmpty() || rangeEnd.isEmpty())
            return fail(QStringLiteral("Выберите обе даты интервала."));

        start = QDate::fromString(rangeStart, Qt::ISODate);
        end = QDate::fromString(rangeEnd, Qt::ISODate);
        if (!start.isValid() || !end.isValid())
            return fail(QStringLiteral("Некорректная дата интервала."));
        if (start > end)
            return fail(QStringLiteral("Дата начала не может быть позже даты окончания."));
        if (start.daysTo(end) > kMaxHistoryDays)
            return fail(QStringLiteral("Максимальный интервал — %1 дней.").arg(kMaxHistoryDays));
        result.insert(QStringLiteral("period"), QStringLiteral("custom"));
    } else {
        end = today;
        if (period == QLatin1String("all")) {
            start = db.minSnapshotDate();
            if (!start.isValid())
                start = parseIsoDate(projectStartDate);
            if (!start.isValid())
                start = end.addDays(-kMaxHistoryDays);
        } else {
            bool ok = false;
            const int days = periodToDays(period, &ok);
            if (!ok)
                return fail(QStringLiteral("Неизвестный период."));
            start = end.addDays(-(days - 1));
        }

        if (monthly && period != QLatin1String("all") && period.endsWith(QLatin1Char('m'))) {
            const int months = period.left(period.size() - 1).toInt();
            if (months > 0)
                start = startOfMonth(end).addMonths(-(months - 1));
        }

        if (!start.isValid() || start > end)
            return fail(QStringLiteral("Некорректный период."));
        if (start.daysTo(end) > kMaxHistoryDays)
            return fail(QStringLiteral("Максимальный интервал — %1 дней.").arg(kMaxHistoryDays));
    }

    result.insert(QStringLiteral("custom"), custom);
    result.insert(QStringLiteral("start"), start.toString(Qt::ISODate));
    result.insert(QStringLiteral("end"), end.toString(Qt::ISODate));

    QSet<qint64> selected;
    for (qint64 id : selectedIds)
        selected.insert(id);
    if (selected.isEmpty())
        return result;

    QSet<qint64> prefixIds;
    for (const TagRow &tag : allTags) {
        if (isProjectTag(tag.name))
            prefixIds.insert(tag.id);
    }
    const bool useSnapshots = !prefixIds.isEmpty() && selected == prefixIds;

    QVariantList pensioners;
    QVariantList volunteers;

    if (useSnapshots) {
        result.insert(QStringLiteral("source"), QStringLiteral("snapshots"));

        const QVector<SnapshotRow> rows = db.snapshots(start, end);
        SnapshotRow baseline;
        const bool hasBaseline = db.snapshotBefore(start, &baseline);
        bool approximate = hasBaseline && baseline.source == QLatin1String("backfill");
        for (const SnapshotRow &row : rows) {
            if (row.source == QLatin1String("backfill"))
                approximate = true;
        }
        result.insert(QStringLiteral("approximate"), approximate);

        int previousProject = hasBaseline ? baseline.projectUsers : -1;
        int previousVolunteers = hasBaseline ? baseline.volunteers : -1;

        if (monthly) {
            int currentProject = previousProject;
            int currentVolunteers = previousVolunteers;
            int index = 0;

            for (QDate cursor = startOfMonth(start); cursor <= end; cursor = cursor.addMonths(1)) {
                QDate monthEnd = cursor.addMonths(1).addDays(-1);
                if (monthEnd > end)
                    monthEnd = end;

                while (index < rows.size() && rows.at(index).date <= monthEnd) {
                    currentProject = rows.at(index).projectUsers;
                    currentVolunteers = rows.at(index).volunteers;
                    ++index;
                }

                const QVariant projectCount =
                    (currentProject >= 0 && previousProject >= 0)
                    ? QVariant(currentProject - previousProject)
                    : QVariant();
                const QVariant volunteerCount =
                    (currentVolunteers >= 0 && previousVolunteers >= 0)
                    ? QVariant(currentVolunteers - previousVolunteers)
                    : QVariant();

                pensioners.append(seriesPoint(cursor, projectCount, true));
                volunteers.append(seriesPoint(cursor, volunteerCount, true));

                previousProject = currentProject;
                previousVolunteers = currentVolunteers;
            }
        } else {
            int currentProject = previousProject;
            int currentVolunteers = previousVolunteers;
            int index = 0;

            for (QDate cursor = start; cursor <= end; cursor = cursor.addDays(1)) {
                while (index < rows.size() && rows.at(index).date <= cursor) {
                    currentProject = rows.at(index).projectUsers;
                    currentVolunteers = rows.at(index).volunteers;
                    ++index;
                }
                pensioners.append(seriesPoint(
                    cursor, currentProject >= 0 ? QVariant(currentProject) : QVariant(), false));
                volunteers.append(seriesPoint(
                    cursor, currentVolunteers >= 0 ? QVariant(currentVolunteers) : QVariant(), false));
            }
        }
    } else {
        result.insert(QStringLiteral("source"), QStringLiteral("tags"));
        result.insert(QStringLiteral("approximate"), true);

        const QVector<QDate> created = db.createdDatesForTags(selectedIds);

        if (monthly) {
            int previous = 0;
            for (const QDate &day : created) {
                if (day.isValid() && day < start)
                    ++previous;
            }

            for (QDate cursor = startOfMonth(start); cursor <= end; cursor = cursor.addMonths(1)) {
                QDate monthEnd = cursor.addMonths(1).addDays(-1);
                if (monthEnd > end)
                    monthEnd = end;

                int value = 0;
                for (const QDate &day : created) {
                    if (day.isValid() && day <= monthEnd)
                        ++value;
                }
                pensioners.append(seriesPoint(cursor, QVariant(value - previous), true));
                previous = value;
            }
        } else {
            QHash<QDate, int> perDay;
            int current = 0;
            for (const QDate &day : created) {
                if (!day.isValid())
                    continue;
                if (day < start)
                    ++current;
                else if (day <= end)
                    perDay[day] += 1;
            }

            for (QDate cursor = start; cursor <= end; cursor = cursor.addDays(1)) {
                current += perDay.value(cursor, 0);
                pensioners.append(seriesPoint(cursor, QVariant(current), false));
            }
        }
    }

    result.insert(QStringLiteral("pensioners"), pensioners);
    result.insert(QStringLiteral("volunteers"), volunteers);
    return result;
}
