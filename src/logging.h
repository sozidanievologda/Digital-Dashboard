#pragma once

#include <QString>

namespace Logging {

// Installs a Qt message handler that writes to the application data directory
// (or DD_LOG_FILE) and returns the resulting log path.
QString install(const QString &fileName);

QString filePath();

}
