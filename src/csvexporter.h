#pragma once

#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QVector>

#include "types.h"

class CsvExporter
{
public:
    static bool writeParticipants(const QVector<ParticipantRow> &rows,
                                  const QUrl &fileUrl,
                                  QString *error = nullptr);
    static bool writeHistory(const QVariantMap &history,
                             const QUrl &fileUrl,
                             QString *error = nullptr);

private:
    static QString cell(QString value);
};
