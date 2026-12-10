import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: window

    property int currentView: 0

    function focusSearch() {
        window.currentView = 1;
        Qt.callLater(function() { participantsPage.focusSearch(); });
    }

    function searchEverywhere(query) {
        controller.setSearchAllUsers(true);
        window.currentView = 1;
        Qt.callLater(function() {
            participantsPage.applyExternalSearch(query);
            participantsPage.focusSearch();
        });
    }

    function openParticipant(id) {
        window.currentView = 1;
        Qt.callLater(function() { participantsPage.openParticipant(id); });
    }

    visible: true
    width: 1360
    height: 860
    minimumWidth: 1080
    minimumHeight: 700
    title: "Цифровой наставник — дашборд"
    color: Theme.bg

    Binding {
        target: Theme
        property: "dark"
        value: controller.theme !== "light"
    }

    Shortcut {
        sequence: "F5"
        onActivated: controller.syncNow(false)
    }

    Shortcut {
        sequence: "Ctrl+R"
        onActivated: controller.syncNow(false)
    }

    Shortcut {
        sequence: "Ctrl+Shift+R"
        onActivated: fullSyncConfirm.ask("Полная синхронизация",
                                         "Приложение заново загрузит всех пользователей из CRM. "
                                         + "Это может занять несколько минут.",
                                         "Запустить", false)
    }

    Shortcut {
        sequence: "Ctrl+1"
        onActivated: window.currentView = 0
    }

    Shortcut {
        sequence: "Ctrl+2"
        onActivated: window.currentView = 1
    }

    Shortcut {
        sequence: "Ctrl+3"
        onActivated: window.currentView = 2
    }

    Shortcut {
        sequence: "Ctrl+,"
        onActivated: window.currentView = 2
    }

    Shortcut {
        sequence: "Ctrl+F"
        onActivated: {
            if (commandPalette.opened)
                commandPalette.close();
            window.focusSearch();
        }
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: {
            if (commandPalette.opened)
                commandPalette.close();
            else
                commandPalette.openPalette();
        }
    }

    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: Qt.quit()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.preferredWidth: 236
            Layout.fillHeight: true
            currentView: window.currentView
            notificationCount: notifications.unread
            onViewSelected: function(index) { window.currentView = index }
            onCommandPaletteRequested: commandPalette.openPalette()
            onNotificationsRequested: notifications.open()
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            StackLayout {
                anchors.fill: parent
                currentIndex: window.currentView

                DashboardPage {
                    id: dashboardPage
                    onNavigateSettings: window.currentView = 2
                }

                ParticipantsPage {
                    id: participantsPage
                }

                SettingsPage {
                    id: settingsPage
                }
            }
        }
    }

    Toast {
        id: toast
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 24
        z: 100
    }

    NotificationCenter {
        id: notifications
    }

    CommandPalette {
        id: commandPalette
        actions: [
            {
                category: "Раздел",
                label: "Открыть дашборд",
                hint: "Ctrl+1",
                keywords: "главная статистика график",
                run: function() { window.currentView = 0; }
            },
            {
                category: "Раздел",
                label: "Открыть участников",
                hint: "Ctrl+2",
                keywords: "люди таблица проект crm",
                run: function() { window.currentView = 1; }
            },
            {
                category: "Раздел",
                label: "Открыть настройки",
                hint: "Ctrl+3",
                keywords: "api ключ синхронизация тема",
                run: function() { window.currentView = 2; }
            },
            {
                category: "Действие",
                label: "Найти участника",
                hint: "Ctrl+F",
                keywords: "поиск фильтр",
                run: function() { window.focusSearch(); }
            },
            {
                category: "Действие",
                label: "Добавить участника",
                hint: "Ctrl+N",
                keywords: "создать новый ученик",
                run: function() {
                    window.currentView = 1;
                    Qt.callLater(function() { participantsPage.openCreateParticipant(); });
                }
            },
            {
                category: "Синхронизация",
                label: "Обновить данные из CRM",
                hint: "F5",
                keywords: "sync обновить загрузить",
                run: function() { controller.syncNow(false); }
            },
            {
                category: "Синхронизация",
                label: "Полная синхронизация",
                hint: "Ctrl+Shift+R",
                keywords: "sync перезагрузить всё",
                run: function() {
                    fullSyncConfirm.ask("Полная синхронизация",
                                        "Приложение заново загрузит всех пользователей из CRM. "
                                        + "Это может занять несколько минут.",
                                        "Запустить", false);
                }
            },
            {
                category: "Экспорт",
                label: "Экспортировать участников в CSV",
                hint: "",
                keywords: "csv скачать таблица",
                run: function() {
                    window.currentView = 1;
                    Qt.callLater(function() { participantsPage.openExport(); });
                }
            },
            {
                category: "Экспорт",
                label: "Экспортировать историю в CSV",
                hint: "",
                keywords: "csv скачать график",
                run: function() {
                    window.currentView = 0;
                    Qt.callLater(function() { dashboardPage.openHistoryExport(); });
                }
            },
            {
                category: "Вид",
                label: "Сменить тему",
                hint: "",
                keywords: "светлая тёмная оформление",
                run: function() {
                    controller.setTheme(controller.theme === "dark" ? "light" : "dark");
                }
            },
            {
                category: "Окно",
                label: "Показать уведомления",
                hint: "",
                keywords: "события ошибки синхронизация",
                run: function() { notifications.open(); }
            }
        ]

        onParticipantActivated: function(id) { window.openParticipant(id); }
        onSearchAllRequested: function(query) { window.searchEverywhere(query); }
    }

    ConfirmDialog {
        id: fullSyncConfirm
        onConfirmed: controller.syncNow(true)
    }

    Connections {
        target: controller

        function onToast(message, error) {
            toast.show(message, error);
            notifications.push(message, error);
        }
    }
}
