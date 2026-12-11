#include "csvexporter.h"

#include <QFile>
#include <QStringList>

namespace {

bool writeLines(QFile &file, const QStringList &lines, QString *error)
{
    const QByteArray payload = QByteArrayLiteral("\xEF\xBB\xBF")
        + (lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n")).toUtf8();
    if (file.write(payload) < 0) {
        if (error)
            *error = QStringLiteral("Не удалось записать файл: %1").arg(file.errorString());
        return false;
    }
    file.close();
#ifdef Q_OS_UNIX
    QFile::setPermissions(file.fileName(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return true;
}

bool openForWrite(const QUrl &fileUrl, QFile *file, QString *error)
{
    if (!fileUrl.isLocalFile()) {
        if (error)
            *error = QStringLiteral("Не удалось определить путь для сохранения файла.");
        return false;
    }
    file->setFileName(fileUrl.toLocalFile());
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("Не удалось открыть файл: %1").arg(file->errorString());
        return false;
    }
    return true;
}

}

QString CsvExporter::cell(QString value)
{
    if (value.startsWith(QLatin1Char('=')) || value.startsWith(QLatin1Char('+'))
        || value.startsWith(QLatin1Char('-')) || value.startsWith(QLatin1Char('@'))) {
        value.prepend(QLatin1Char('\''));
    }

    if (value.contains(QLatin1Char(';')) || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'))) {
        value.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        value = QLatin1Char('"') + value + QLatin1Char('"');
    }
    return value;
}

bool CsvExporter::writeParticipants(const QVector<ParticipantRow> &rows,
                                    const QUrl &fileUrl,
                                    QString *error)
{
    if (rows.isEmpty()) {
        if (error)
            *error = QStringLiteral("Нет данных для экспорта.");
        return false;
    }

    QFile file;
    if (!openForWrite(fileUrl, &file, error))
        return false;

    QStringList lines;
    lines.append(QStringLiteral(
        "ID;ФИО;В работе;В проекте;Город;Возраст;Возрастная группа;Пол;Статус клиента;"
        "Источник;Способ заведения;Активности;Теги"));

    for (const ParticipantRow &row : rows) {
        QStringList cells;
        cells << QString::number(row.id);
        cells << cell(row.name);
        cells << (row.inWork ? QStringLiteral("Да") : QStringLiteral("Нет"));
        cells << (row.isProject ? QStringLiteral("Да") : QStringLiteral("Нет"));
        cells << cell(row.city);
        cells << (row.age >= 0 ? QString::number(row.age) : QString());
        cells << cell(row.ageGroup);
        cells << cell(row.sex);
        cells << cell(row.status);
        cells << cell(row.advSource);
        cells << cell(row.createSource);
        cells << QString::number(row.projectActivities);
        cells << cell(row.tags.join(QStringLiteral(", ")));
        lines.append(cells.join(QLatin1Char(';')));
    }

    return writeLines(file, lines, error);
}

bool CsvExporter::writeHistory(const QVariantMap &history,
                               const QUrl &fileUrl,
                               QString *error)
{
    const QVariantList points = history.value(QStringLiteral("pensioners")).toList();
    if (points.isEmpty()) {
        if (error)
            *error = QStringLiteral("Нет данных для экспорта.");
        return false;
    }

    QFile file;
    if (!openForWrite(fileUrl, &file, error))
        return false;

    const QVariantList volunteers = history.value(QStringLiteral("volunteers")).toList();
    const bool monthly = history.value(QStringLiteral("group")).toString()
        == QLatin1String("month");

    QStringList lines;
    lines.append(monthly ? QStringLiteral("month;new_participants;volunteers")
                         : QStringLiteral("date;pensioners;volunteers"));

    const auto countText = [](const QVariant &value) {
        return value.isValid() && !value.isNull() ? QString::number(value.toLongLong())
                                                  : QString();
    };

    for (int index = 0; index < points.size(); ++index) {
        const QVariantMap point = points.at(index).toMap();
        QString volunteerCount;
        if (index < volunteers.size())
            volunteerCount = countText(volunteers.at(index).toMap().value(QStringLiteral("count")));

        lines.append(QStringList{point.value(QStringLiteral("date")).toString(),
                                 countText(point.value(QStringLiteral("count"))),
                                 volunteerCount}
                         .join(QLatin1Char(';')));
    }

    return writeLines(file, lines, error);
}
