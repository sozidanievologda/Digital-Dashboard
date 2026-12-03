#include "syncservice.h"

#include "syncengine.h"

#include <QDebug>
#include <QMetaObject>
#include <QtConcurrent/QtConcurrentRun>

SyncService::SyncService(QObject *parent)
    : QObject(parent)
{
    connect(&watcher_, &QFutureWatcher<SyncResult>::finished, this, [this]() {
        const SyncResult result = watcher_.result();
        running_ = false;
        emit runningChanged();
        if (result.ok) {
            qInfo().noquote() << "SyncService: синхронизация завершена";
            emit finished(true, QString());
        } else {
            qWarning().noquote() << "SyncService: ошибка синхронизации:" << result.error;
            emit finished(false, result.error);
        }
    });
}

SyncService::~SyncService()
{
    if (watcher_.isRunning())
        watcher_.waitForFinished();
}

void SyncService::setConfigProvider(ConfigProvider provider)
{
    provider_ = std::move(provider);
}

bool SyncService::isRunning() const
{
    return running_;
}

void SyncService::start(bool forceFull)
{
    if (running_)
        return;

    if (!provider_) {
        emit finished(false, QStringLiteral("Настройки приложения недоступны."));
        return;
    }

    const SyncConfig config = provider_();
    if (config.apiKey.trimmed().isEmpty()) {
        emit finished(false, QStringLiteral("API-ключ не задан. Укажите его в настройках."));
        return;
    }

    running_ = true;
    emit runningChanged();
    emit started();

    QFuture<SyncResult> future = QtConcurrent::run([config, forceFull, this]() {
        return SyncEngine::run(config, forceFull, [this](const QString &message, int percent) {
            QMetaObject::invokeMethod(
                this,
                [this, message, percent]() { emit progressChanged(message, percent); },
                Qt::QueuedConnection);
        });
    });
    watcher_.setFuture(future);
}
