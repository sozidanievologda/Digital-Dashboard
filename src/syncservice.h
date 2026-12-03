#pragma once

#include <QFutureWatcher>
#include <QObject>

#include <functional>

#include "types.h"

class SyncService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)

public:
    using ConfigProvider = std::function<SyncConfig()>;

    explicit SyncService(QObject *parent = nullptr);
    ~SyncService() override;

    void setConfigProvider(ConfigProvider provider);
    bool isRunning() const;

    Q_INVOKABLE void start(bool forceFull = false);

signals:
    void started();
    void progressChanged(const QString &message, int percent);
    void finished(bool ok, const QString &error);
    void runningChanged();

private:
    ConfigProvider provider_;
    QFutureWatcher<SyncResult> watcher_;
    bool running_ = false;
};
