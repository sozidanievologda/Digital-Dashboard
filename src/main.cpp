#include "appsettings.h"
#include "controller.h"
#include "logging.h"
#include "syncengine.h"

#include <QAction>
#include <QCoreApplication>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMenu>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QWindow>

#include <cstdio>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
void attachParentConsole()
{
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output != nullptr && output != INVALID_HANDLE_VALUE)
        return;

    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;

    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

#ifdef _MSC_VER
    FILE *stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
    freopen_s(&stream, "CONIN$", "r", stdin);
#else
    std::freopen("CONOUT$", "w", stdout);
    std::freopen("CONOUT$", "w", stderr);
    std::freopen("CONIN$", "r", stdin);
#endif
}
#endif

void setupIdentity()
{
    QCoreApplication::setOrganizationName(QStringLiteral("DigitalMentor"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("digital-mentor.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DigitalDashboard"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
}

void logArguments()
{
    qInfo().noquote() << "Arguments:"
                      << QCoreApplication::arguments().mid(1).join(QLatin1Char(' '));
}

void printUsage()
{
    QTextStream out(stdout);
    out << "Digital Dashboard — десктопный дашборд проекта «Цифровой наставник»\n\n"
        << "Использование:\n"
        << "  digital-dashboard                 запустить приложение\n"
        << "  digital-dashboard --smoke-test    загрузить интерфейс и сразу выйти\n"
        << "  digital-dashboard --screenshot F  сохранить снимок окна в файл F и выйти\n"
        << "  digital-dashboard --view N        открыть раздел N (0 — дашборд, 1 — участники, 2 — настройки)\n"
        << "  digital-dashboard --theme T       тема оформления: dark или light\n"
        << "  digital-dashboard --period P      период графика: 7d, 30d, 90d, 12m, all\n"
        << "  digital-dashboard --group G       группировка графика: day или month\n"
        << "  digital-dashboard --search S      открыть участников с поиском S\n"
        << "  digital-dashboard --all-users     искать по всей CRM, а не только по проекту\n"
        << "  digital-dashboard --participant-id N  открыть карточку участника с ID N\n"
        << "  digital-dashboard --export-csv F  выгрузить участников в CSV без запуска окна\n"
        << "  digital-dashboard --sync          синхронизировать данные без GUI\n"
        << "  digital-dashboard --sync --full   принудительно полная синхронизация\n"
        << "  digital-dashboard --help          показать эту справку\n\n"
        << "Переменные окружения для разработки:\n"
        << "  DD_API_KEY, DD_AUTH_URL, DD_USERS_URL, DD_MANAGERS_URL, DD_COMPANY_API,\n"
        << "  DD_DATABASE_PATH, DD_PROJECT_TAG_PREFIX, DD_PROJECT_TAG_NAMES,\n"
        << "  DD_PROJECT_START_DATE\n";
}

int runHeadlessSync(bool forceFull)
{
    AppSettings settings;
    SyncConfig config = settings.syncConfig();
    if (config.apiKey.trimmed().isEmpty()) {
        QTextStream(stderr) << "API-ключ не задан (DD_API_KEY или настройки приложения).\n";
        return 2;
    }

    const SyncResult result = SyncEngine::run(
        config, forceFull, [](const QString &message, int percent) {
            QTextStream(stderr) << "[" << percent << "%] " << message << "\n";
        });

    QTextStream out(stdout);
    if (!result.ok) {
        out << "ERROR: " << result.error << "\n";
        return 1;
    }

    out << "OK\n"
        << "mode=" << result.mode << "\n"
        << "users=" << result.projectUsers << "\n"
        << "total_users=" << result.totalUsers << "\n"
        << "volunteers=" << result.volunteers << "\n"
        << "loaded_users=" << result.loadedUsers << "\n"
        << "loaded_managers=" << result.loadedManagers << "\n"
        << "finished_at=" << result.finishedAt << "\n";
    return 0;
}

int runHeadlessExport(const QString &path, const QString &search, bool allUsers)
{
    DashboardController controller;
    controller.initialize();
    if (!search.isEmpty())
        controller.setSearch(search);
    if (allUsers)
        controller.setSearchAllUsers(true);

    QFile::remove(path);
    controller.exportCsv(QUrl::fromLocalFile(path));

    if (!QFileInfo::exists(path)) {
        QTextStream(stderr) << "Не удалось экспортировать участников: нет данных или файл недоступен.\n";
        return 1;
    }

    QTextStream(stdout) << "CSV экспортирован: " << path << "\n";
    return 0;
}

}

int main(int argc, char *argv[])
{
#ifdef Q_OS_UNIX
    // Files contain PII and an API key, so create them private by default.
    umask(0077);
#endif

#ifdef Q_OS_WIN
    bool consoleRequested = false;
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument == QLatin1String("--sync")
            || argument == QLatin1String("--help")
            || argument == QLatin1String("-h")
            || argument == QLatin1String("--export-csv")
            || argument.startsWith(QLatin1String("--export-csv="))) {
            consoleRequested = true;
            break;
        }
    }
    if (consoleRequested)
        attachParentConsole();
#endif

    bool headless = false;
    bool forceFull = false;
    bool smokeTest = false;
    QString screenshotPath;
    QString theme;
    QString period;
    QString group;
    QString exportCsvPath;
    QString initialSearch;
    bool allUsers = false;
    qint64 participantId = 0;
    int initialView = 0;

    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument == QLatin1String("--sync"))
            headless = true;
        else if (argument == QLatin1String("--full"))
            forceFull = true;
        else if (argument == QLatin1String("--smoke-test"))
            smokeTest = true;
        else if (argument == QLatin1String("--screenshot") && i + 1 < argc)
            screenshotPath = QString::fromLocal8Bit(argv[++i]);
        else if (argument.startsWith(QLatin1String("--screenshot=")))
            screenshotPath = argument.mid(QStringLiteral("--screenshot=").size());
        else if (argument == QLatin1String("--view") && i + 1 < argc)
            initialView = qBound(0, QString::fromLocal8Bit(argv[++i]).toInt(), 2);
        else if (argument.startsWith(QLatin1String("--view=")))
            initialView = qBound(0, argument.mid(QStringLiteral("--view=").size()).toInt(), 2);
        else if (argument == QLatin1String("--theme") && i + 1 < argc)
            theme = QString::fromLocal8Bit(argv[++i]).trimmed().toLower();
        else if (argument.startsWith(QLatin1String("--theme=")))
            theme = argument.mid(QStringLiteral("--theme=").size()).trimmed().toLower();
        else if (argument == QLatin1String("--period") && i + 1 < argc)
            period = QString::fromLocal8Bit(argv[++i]).trimmed();
        else if (argument.startsWith(QLatin1String("--period=")))
            period = argument.mid(QStringLiteral("--period=").size()).trimmed();
        else if (argument == QLatin1String("--group") && i + 1 < argc)
            group = QString::fromLocal8Bit(argv[++i]).trimmed();
        else if (argument.startsWith(QLatin1String("--group=")))
            group = argument.mid(QStringLiteral("--group=").size()).trimmed();
        else if (argument == QLatin1String("--search") && i + 1 < argc)
            initialSearch = QString::fromLocal8Bit(argv[++i]);
        else if (argument.startsWith(QLatin1String("--search=")))
            initialSearch = argument.mid(QStringLiteral("--search=").size());
        else if (argument == QLatin1String("--all-users"))
            allUsers = true;
        else if (argument == QLatin1String("--participant-id") && i + 1 < argc)
            participantId = QString::fromLocal8Bit(argv[++i]).toLongLong();
        else if (argument.startsWith(QLatin1String("--participant-id=")))
            participantId = argument.mid(QStringLiteral("--participant-id=").size()).toLongLong();
        else if (argument == QLatin1String("--export-csv") && i + 1 < argc)
            exportCsvPath = QString::fromLocal8Bit(argv[++i]);
        else if (argument.startsWith(QLatin1String("--export-csv=")))
            exportCsvPath = argument.mid(QStringLiteral("--export-csv=").size());
        else if (argument == QLatin1String("--help") || argument == QLatin1String("-h")) {
            printUsage();
            return 0;
        }
    }

    if (headless) {
        setupIdentity();
        Logging::install(QStringLiteral("digital-dashboard.log"));
        QCoreApplication app(argc, argv);
        logArguments();
        return runHeadlessSync(forceFull);
    }

    if (!exportCsvPath.isEmpty()) {
        setupIdentity();
        Logging::install(QStringLiteral("digital-dashboard.log"));
        QCoreApplication app(argc, argv);
        logArguments();
        return runHeadlessExport(exportCsvPath, initialSearch, allUsers);
    }

    setupIdentity();
    Logging::install(QStringLiteral("digital-dashboard.log"));
    QApplication app(argc, argv);
    logArguments();
    app.setApplicationDisplayName(QStringLiteral("Цифровой наставник — дашборд"));

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    DashboardController controller;
    controller.initialize();
    if (theme == QLatin1String("light") || theme == QLatin1String("dark"))
        controller.setTheme(theme);
    if (!initialSearch.isEmpty())
        controller.setSearch(initialSearch);
    if (allUsers)
        controller.setSearchAllUsers(true);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() {
            qCritical().noquote() << "QML object creation failed";
            QCoreApplication::exit(1);
        },
        Qt::QueuedConnection);

    qInfo().noquote() << "Loading QML module DigitalDashboard/Main";
    engine.loadFromModule(QStringLiteral("DigitalDashboard"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        qCritical().noquote() << "QML engine loaded no root objects";
        return 1;
    }

    auto *mainWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (mainWindow == nullptr) {
        qCritical().noquote() << "QML root object is not a QQuickWindow";
        return 1;
    }
    qInfo().noquote() << "QML module loaded";

    QIcon appIcon(QStringLiteral(":/qt/qml/DigitalDashboard/qml/assets/logo.png"));
    if (appIcon.isNull())
        appIcon = app.style()->standardIcon(QStyle::SP_ComputerIcon);
    app.setWindowIcon(appIcon);

    QSettings windowSettings;
    const QRect savedGeometry = windowSettings.value(QStringLiteral("window/geometry")).toRect();
    if (savedGeometry.width() >= 640 && savedGeometry.height() >= 480) {
        bool onScreen = false;
        for (const QScreen *screen : QGuiApplication::screens()) {
            if (screen->availableGeometry().intersects(savedGeometry)) {
                onScreen = true;
                break;
            }
        }
        if (onScreen)
            mainWindow->setGeometry(savedGeometry);
    }
    if (windowSettings.value(QStringLiteral("window/maximized"), false).toBool())
        mainWindow->showMaximized();

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [mainWindow]() {
        QSettings settings;
        const bool maximized = mainWindow->visibility() == QWindow::Maximized;
        if (!maximized)
            settings.setValue(QStringLiteral("window/geometry"), mainWindow->geometry());
        settings.setValue(QStringLiteral("window/maximized"), maximized);
    });

    QSystemTrayIcon *tray = nullptr;
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        tray = new QSystemTrayIcon(appIcon, &app);
        tray->setToolTip(QStringLiteral("Цифровой наставник — дашборд"));

        auto *trayMenu = new QMenu();
        QObject::connect(&app, &QCoreApplication::aboutToQuit, trayMenu,
                         &QObject::deleteLater);
        QAction *openAction = trayMenu->addAction(QStringLiteral("Открыть"));
        QObject::connect(openAction, &QAction::triggered, &app, [mainWindow]() {
            mainWindow->show();
            mainWindow->raise();
            mainWindow->requestActivate();
        });
        QAction *syncAction = trayMenu->addAction(QStringLiteral("Синхронизировать"));
        QObject::connect(syncAction, &QAction::triggered, &controller,
                         [&controller]() { controller.syncNow(false); });
        const auto updateSyncAction = [&controller, syncAction]() {
            syncAction->setEnabled(controller.apiKeyConfigured() && !controller.syncing());
        };
        QObject::connect(&controller, &DashboardController::syncStateChanged, syncAction,
                         updateSyncAction);
        QObject::connect(&controller, &DashboardController::settingsChanged, syncAction,
                         updateSyncAction);
        updateSyncAction();
        QAction *hideAction = trayMenu->addAction(QStringLiteral("Свернуть в трей"));
        QObject::connect(hideAction, &QAction::triggered, &app,
                         [mainWindow]() { mainWindow->hide(); });
        trayMenu->addSeparator();
        QAction *quitAction = trayMenu->addAction(QStringLiteral("Выход"));
        QObject::connect(quitAction, &QAction::triggered, &app, &QCoreApplication::quit);
        tray->setContextMenu(trayMenu);

        QObject::connect(tray, &QSystemTrayIcon::activated, &app,
                         [mainWindow](QSystemTrayIcon::ActivationReason reason) {
                             if (reason != QSystemTrayIcon::Trigger
                                 && reason != QSystemTrayIcon::DoubleClick) {
                                 return;
                             }
                             mainWindow->show();
                             mainWindow->raise();
                             mainWindow->requestActivate();
                         });

        QObject::connect(&controller, &DashboardController::syncFinished, &app,
                         [mainWindow, tray](bool ok, const QString &error) {
                             if (!tray->supportsMessages() || mainWindow->isActive())
                                 return;
                             const QString title = ok
                                 ? QStringLiteral("Синхронизация завершена")
                                 : QStringLiteral("Ошибка синхронизации");
                             const QString body = ok
                                 ? QStringLiteral("Данные из CRM обновлены.")
                                 : error;
                             tray->showMessage(title, body,
                                               ok ? QSystemTrayIcon::Information
                                                  : QSystemTrayIcon::Warning,
                                               5000);
                         });

        tray->show();
    }

    if (initialView != 0 || participantId > 0)
        engine.rootObjects().first()->setProperty("currentView", participantId > 0 ? 1 : initialView);

    if (!initialSearch.isEmpty()) {
        if (QObject *search = engine.rootObjects().first()->findChild<QObject *>(
                QStringLiteral("participantSearch")))
            search->setProperty("text", initialSearch);
    }

    if (participantId > 0) {
        if (QObject *participantsPage = engine.rootObjects().first()->findChild<QObject *>(
                QStringLiteral("participantsPage"))) {
            const bool invoked = QMetaObject::invokeMethod(
                participantsPage,
                "openParticipant",
                Q_ARG(QVariant, QVariant::fromValue(participantId)));
            if (!invoked)
                qWarning() << "Не удалось открыть карточку участника" << participantId;
        }
    }

    if (!period.isEmpty() || !group.isEmpty()) {
        if (QObject *dashboard = engine.rootObjects().first()->findChild<QObject *>(
                QStringLiteral("dashboardPage"))) {
            if (!period.isEmpty())
                dashboard->setProperty("period", period);
            if (!group.isEmpty())
                dashboard->setProperty("group", group);
        }
    }

    if (!screenshotPath.isEmpty()) {
        QTimer::singleShot(1400, &app, [&app, &engine, screenshotPath]() {
            if (!engine.rootObjects().isEmpty()) {
                if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
                    const QImage image = window->grabWindow();
                    if (image.isNull() || !image.save(screenshotPath))
                        qWarning().noquote() << "Не удалось сохранить снимок окна:" << screenshotPath;
                    else
                        qInfo().noquote() << "Снимок окна сохранён:" << screenshotPath;
                }
            }
            app.quit();
        });
    } else if (smokeTest) {
        QTimer::singleShot(1200, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
