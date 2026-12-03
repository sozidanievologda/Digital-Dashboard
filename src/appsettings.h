#pragma once

#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "types.h"

class AppSettings
{
public:
    AppSettings();

    QString apiKey() const;
    QString authUrl() const;
    QString usersUrl() const;
    QString managersUrl() const;
    QString companyApi() const;

    QString projectTagPrefix() const;
    QStringList projectTagNames() const;
    QString projectStartDate() const;

    int refreshIntervalSeconds() const;
    int dataTtlSeconds() const;
    int fullSyncIntervalSeconds() const;
    int incrementalOverlapSeconds() const;

    QString databasePath() const;
    QString theme() const;
    void setTheme(const QString &theme);
    bool searchAllUsers() const;
    void setSearchAllUsers(bool allUsers);

    bool hasStoredTagSelection() const;
    QStringList selectedTagIds() const;
    void setSelectedTagIds(const QStringList &ids);
    void clearTagSelection();

    SyncConfig syncConfig() const;
    QVariantMap toMap() const;
    void updateFromMap(const QVariantMap &values);

private:
    bool contains(const QString &key) const;
    void protectFiles();
    static QString defaultDatabasePath();

    QSettings settings_;
};
