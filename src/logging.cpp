#include "logging.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QSysInfo>

#include <cstdio>

namespace {

constexpr qint64 kMaxLogSize = 5 * 1024 * 1024;

QMutex g_mutex;
QFile g_file;
QString g_path;

const char *levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return "DEBUG";
    case QtInfoMsg:
        return "INFO";
    case QtWarningMsg:
        return "WARN";
    case QtCriticalMsg:
        return "ERROR";
    case QtFatalMsg:
        return "FATAL";
    }
    return "LOG";
}

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QString category = QString::fromLatin1(context.category ? context.category : "default");
    const QString line = QStringLiteral("%1 [%2] [%3] %4\n")
                             .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
                                  QString::fromLatin1(levelName(type)),
                                  category,
                                  message);
    const QByteArray payload = line.toUtf8();

    QMutexLocker locker(&g_mutex);
    if (g_file.isOpen()) {
        g_file.write(payload);
        g_file.flush();
    }
    std::fwrite(payload.constData(), 1, static_cast<size_t>(payload.size()), stderr);
    std::fflush(stderr);
}

}

QString Logging::install(const QString &fileName)
{
    QString path = qEnvironmentVariable("DD_LOG_FILE").trimmed();
    if (path.isEmpty()) {
        const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        path = QDir(directory).filePath(fileName);
    }

    const QFileInfo info(path);
    QDir().mkpath(info.absolutePath());

    if (info.exists() && info.size() > kMaxLogSize) {
        const QString rotated = path + QStringLiteral(".1");
        QFile::remove(rotated);
        QFile::rename(path, rotated);
    }

    bool opened = false;
    {
        QMutexLocker locker(&g_mutex);
        g_path = path;
        g_file.setFileName(path);
        opened = g_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    }

#ifdef Q_OS_UNIX
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif

    qInstallMessageHandler(messageHandler);
    if (!opened)
        qWarning().noquote() << "Failed to open log file:" << path;
    qInfo().noquote() << "Log file:" << path;
    qInfo().noquote() << "Application:" << QCoreApplication::applicationName()
                      << QCoreApplication::applicationVersion()
                      << "Qt:" << qVersion()
                      << "OS:" << QSysInfo::prettyProductName();
    return path;
}

QString Logging::filePath()
{
    QMutexLocker locker(&g_mutex);
    return g_path;
}
