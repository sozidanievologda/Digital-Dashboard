#include "appsettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {

QString envText(const char *name)
{
    return qEnvironmentVariable(name).trimmed();
}

QString textOr(const QSettings &settings, const QString &key, const QString &fallback)
{
    const QString value = settings.value(key).toString().trimmed();
    return value.isEmpty() ? fallback : value;
}

int intOr(const QSettings &settings, const QString &key, int fallback, int minimum, int maximum)
{
    bool ok = false;
    const int value = settings.value(key, fallback).toInt(&ok);
    return qBound(minimum, ok ? value : fallback, maximum);
}

QStringList splitNames(const QString &value)
{
    QStringList names;
    for (const QString &part : value.split(',', Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            names.append(trimmed);
    }
    return names;
}

}

AppSettings::AppSettings()
    : settings_()
{
    protectFiles();
}

bool AppSettings::contains(const QString &key) const
{
    return settings_.contains(key);
}

void AppSettings::protectFiles()
{
#ifdef Q_OS_UNIX
    const QFileInfo info(settings_.fileName());
    const QString directory = info.absolutePath();
    QDir().mkpath(directory);

    QFile::setPermissions(directory, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                       | QFileDevice::ExeOwner);
    if (QFile::exists(info.fileName())) {
        QFile::setPermissions(info.fileName(),
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
#endif
}

QString AppSettings::defaultDatabasePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
#ifdef Q_OS_UNIX
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                   | QFileDevice::ExeOwner);
    QDir parent(dir);
    if (parent.cdUp()) {
        QFile::setPermissions(parent.absolutePath(),
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
    }
#endif
    return QDir(dir).filePath(QStringLiteral("dashboard.db"));
}

QString AppSettings::apiKey() const
{
    const QString fromEnv = envText("DD_API_KEY");
    return fromEnv.isEmpty() ? textOr(settings_, QStringLiteral("crm/apiKey"), QString()) : fromEnv;
}

QString AppSettings::authUrl() const
{
    const QString fromEnv = envText("DD_AUTH_URL");
    return fromEnv.isEmpty()
        ? textOr(settings_, QStringLiteral("crm/authUrl"),
                 QStringLiteral("https://api.moyklass.com/v1/company/auth/getToken"))
        : fromEnv;
}

QString AppSettings::usersUrl() const
{
    const QString fromEnv = envText("DD_USERS_URL");
    return fromEnv.isEmpty()
        ? textOr(settings_, QStringLiteral("crm/usersUrl"),
                 QStringLiteral("https://api.moyklass.com/v1/company/users"))
        : fromEnv;
}

QString AppSettings::managersUrl() const
{
    const QString fromEnv = envText("DD_MANAGERS_URL");
    return fromEnv.isEmpty()
        ? textOr(settings_, QStringLiteral("crm/managersUrl"),
                 QStringLiteral("https://api.moyklass.com/v1/company/managers"))
        : fromEnv;
}

QString AppSettings::companyApi() const
{
    const QString fromEnv = envText("DD_COMPANY_API");
    return fromEnv.isEmpty()
        ? textOr(settings_, QStringLiteral("crm/companyApi"),
                 QStringLiteral("https://api.moyklass.com/v1/company"))
        : fromEnv;
}

QString AppSettings::projectTagPrefix() const
{
    const QString fromEnv = envText("DD_PROJECT_TAG_PREFIX");
    return fromEnv.isEmpty()
        ? textOr(settings_, QStringLiteral("project/tagPrefix"), QStringLiteral("ФПГ_МБ35"))
        : fromEnv;
}

QStringList AppSettings::projectTagNames() const
{
    const QString fromEnv = envText("DD_PROJECT_TAG_NAMES");
    if (!fromEnv.isEmpty())
        return splitNames(fromEnv);
    return splitNames(settings_.value(QStringLiteral("project/tagNames")).toString());
}

QString AppSettings::projectStartDate() const
{
    const QString fromEnv = envText("DD_PROJECT_START_DATE");
    const QString value = fromEnv.isEmpty()
        ? textOr(settings_, QStringLiteral("project/startDate"), QStringLiteral("2025-02-01"))
        : fromEnv;
    return value;
}

int AppSettings::refreshIntervalSeconds() const
{
    return intOr(settings_, QStringLiteral("sync/refreshIntervalSeconds"), 3600, 30, 86400);
}

int AppSettings::dataTtlSeconds() const
{
    return intOr(settings_, QStringLiteral("sync/dataTtlSeconds"), 3600, 30, 604800);
}

int AppSettings::fullSyncIntervalSeconds() const
{
    return intOr(settings_, QStringLiteral("sync/fullSyncIntervalSeconds"), 86400, 3600, 2592000);
}

int AppSettings::incrementalOverlapSeconds() const
{
    return intOr(settings_, QStringLiteral("sync/incrementalOverlapSeconds"), 900, 0, 86400);
}

QString AppSettings::databasePath() const
{
    const QString fromEnv = envText("DD_DATABASE_PATH");
    if (!fromEnv.isEmpty())
        return fromEnv;
    return textOr(settings_, QStringLiteral("storage/databasePath"), defaultDatabasePath());
}

QString AppSettings::theme() const
{
    const QString value = settings_.value(QStringLiteral("ui/theme"), QStringLiteral("dark")).toString();
    return value == QLatin1String("light") ? QStringLiteral("light") : QStringLiteral("dark");
}

void AppSettings::setTheme(const QString &theme)
{
    settings_.setValue(QStringLiteral("ui/theme"),
                       theme == QLatin1String("light") ? QStringLiteral("light") : QStringLiteral("dark"));
    settings_.sync();
    protectFiles();
}

bool AppSettings::searchAllUsers() const
{
    return settings_.value(QStringLiteral("search/allUsers"), false).toBool();
}

void AppSettings::setSearchAllUsers(bool allUsers)
{
    settings_.setValue(QStringLiteral("search/allUsers"), allUsers);
    settings_.sync();
    protectFiles();
}

bool AppSettings::hasStoredTagSelection() const
{
    return contains(QStringLiteral("tags/selected"));
}

QStringList AppSettings::selectedTagIds() const
{
    return settings_.value(QStringLiteral("tags/selected")).toStringList();
}

void AppSettings::setSelectedTagIds(const QStringList &ids)
{
    settings_.setValue(QStringLiteral("tags/selected"), ids);
    settings_.sync();
    protectFiles();
}

void AppSettings::clearTagSelection()
{
    settings_.remove(QStringLiteral("tags/selected"));
    settings_.sync();
    protectFiles();
}

SyncConfig AppSettings::syncConfig() const
{
    SyncConfig config;
    config.apiKey = apiKey();
    config.authUrl = authUrl();
    config.usersUrl = usersUrl();
    config.managersUrl = managersUrl();
    config.companyApi = companyApi();
    config.projectTagPrefix = projectTagPrefix();
    config.projectTagNames = projectTagNames();
    config.projectStartDate = projectStartDate();
    config.databasePath = databasePath();
    config.fullSyncIntervalSeconds = fullSyncIntervalSeconds();
    config.incrementalOverlapSeconds = incrementalOverlapSeconds();
    return config;
}

QVariantMap AppSettings::toMap() const
{
    QVariantMap map;
    map.insert(QStringLiteral("apiKey"), apiKey());
    map.insert(QStringLiteral("authUrl"), authUrl());
    map.insert(QStringLiteral("usersUrl"), usersUrl());
    map.insert(QStringLiteral("managersUrl"), managersUrl());
    map.insert(QStringLiteral("companyApi"), companyApi());
    map.insert(QStringLiteral("projectTagPrefix"), projectTagPrefix());
    map.insert(QStringLiteral("projectTagNames"), projectTagNames().join(QStringLiteral(", ")));
    map.insert(QStringLiteral("projectStartDate"), projectStartDate());
    map.insert(QStringLiteral("refreshIntervalSeconds"), refreshIntervalSeconds());
    map.insert(QStringLiteral("dataTtlSeconds"), dataTtlSeconds());
    map.insert(QStringLiteral("fullSyncIntervalSeconds"), fullSyncIntervalSeconds());
    map.insert(QStringLiteral("incrementalOverlapSeconds"), incrementalOverlapSeconds());
    map.insert(QStringLiteral("databasePath"), databasePath());
    map.insert(QStringLiteral("theme"), theme());
    return map;
}

void AppSettings::updateFromMap(const QVariantMap &values)
{
    auto text = [&values](const QString &key, const QString &current) {
        if (!values.contains(key))
            return current;
        return values.value(key).toString().trimmed();
    };

    auto integer = [&values](const QString &key, int current, int minimum, int maximum) {
        if (!values.contains(key))
            return current;
        bool ok = false;
        int parsed = values.value(key).toInt(&ok);
        if (!ok)
            parsed = values.value(key).toString().toInt(&ok);
        return qBound(minimum, ok ? parsed : current, maximum);
    };

    settings_.setValue(QStringLiteral("crm/apiKey"), text(QStringLiteral("apiKey"), apiKey()));
    settings_.setValue(QStringLiteral("crm/authUrl"), text(QStringLiteral("authUrl"), authUrl()));
    settings_.setValue(QStringLiteral("crm/usersUrl"), text(QStringLiteral("usersUrl"), usersUrl()));
    settings_.setValue(QStringLiteral("crm/managersUrl"), text(QStringLiteral("managersUrl"), managersUrl()));
    settings_.setValue(QStringLiteral("crm/companyApi"), text(QStringLiteral("companyApi"), companyApi()));

    settings_.setValue(QStringLiteral("project/tagPrefix"),
                       text(QStringLiteral("projectTagPrefix"), projectTagPrefix()));
    settings_.setValue(QStringLiteral("project/tagNames"),
                       text(QStringLiteral("projectTagNames"), projectTagNames().join(QStringLiteral(", "))));
    settings_.setValue(QStringLiteral("project/startDate"),
                       text(QStringLiteral("projectStartDate"), projectStartDate()));

    settings_.setValue(QStringLiteral("sync/refreshIntervalSeconds"),
                       integer(QStringLiteral("refreshIntervalSeconds"), refreshIntervalSeconds(), 30, 86400));
    settings_.setValue(QStringLiteral("sync/dataTtlSeconds"),
                       integer(QStringLiteral("dataTtlSeconds"), dataTtlSeconds(), 30, 604800));
    settings_.setValue(QStringLiteral("sync/fullSyncIntervalSeconds"),
                       integer(QStringLiteral("fullSyncIntervalSeconds"), fullSyncIntervalSeconds(), 3600, 2592000));
    settings_.setValue(QStringLiteral("sync/incrementalOverlapSeconds"),
                       integer(QStringLiteral("incrementalOverlapSeconds"), incrementalOverlapSeconds(), 0, 86400));

    const QString path = text(QStringLiteral("databasePath"), databasePath());
    if (!path.isEmpty())
        settings_.setValue(QStringLiteral("storage/databasePath"), path);

    const QString themeValue = text(QStringLiteral("theme"), theme()).toLower();
    settings_.setValue(QStringLiteral("ui/theme"),
                       themeValue == QLatin1String("light") ? QStringLiteral("light") : QStringLiteral("dark"));

    settings_.sync();
    protectFiles();
}
