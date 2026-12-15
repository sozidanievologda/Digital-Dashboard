import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: page

    property var s: ({})
    property bool showKey: false
    property bool advanced: false
    property bool connectionOk: false
    property string connectionMessage: ""

    function formatNumber(value) {
        const number = Math.round(Number(value));
        return number.toString().replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    }

    function secondsFromMinutes(value, fallback) {
        const number = Number(value);
        return isFinite(number) && number > 0 ? Math.round(number * 60) : fallback;
    }

    function secondsFromHours(value, fallback) {
        const number = Number(value);
        return isFinite(number) && number > 0 ? Math.round(number * 3600) : fallback;
    }

    function load() {
        s = controller.settingsMap();
        apiKeyField.text = s.apiKey || "";
        authUrlField.text = s.authUrl || "";
        usersUrlField.text = s.usersUrl || "";
        managersUrlField.text = s.managersUrl || "";
        companyApiField.text = s.companyApi || "";
        prefixField.text = s.projectTagPrefix || "";
        namesField.text = s.projectTagNames || "";
        startDateField.text = s.projectStartDate || "";
        refreshField.text = Math.round((s.refreshIntervalSeconds || 3600) / 60);
        ttlField.text = Math.round((s.dataTtlSeconds || 3600) / 60);
        fullSyncField.text = Math.round((s.fullSyncIntervalSeconds || 86400) / 3600);
        dbPathField.text = s.databasePath || "";
    }

    function buildMap() {
        return {
            apiKey: apiKeyField.text.trim(),
            authUrl: authUrlField.text.trim(),
            usersUrl: usersUrlField.text.trim(),
            managersUrl: managersUrlField.text.trim(),
            companyApi: companyApiField.text.trim(),
            projectTagPrefix: prefixField.text.trim(),
            projectTagNames: namesField.text.trim(),
            projectStartDate: startDateField.text.trim(),
            refreshIntervalSeconds: page.secondsFromMinutes(refreshField.text,
                                                           s.refreshIntervalSeconds || 3600),
            dataTtlSeconds: page.secondsFromMinutes(ttlField.text,
                                                    s.dataTtlSeconds || 3600),
            fullSyncIntervalSeconds: page.secondsFromHours(fullSyncField.text,
                                                           s.fullSyncIntervalSeconds || 86400),
            incrementalOverlapSeconds: s.incrementalOverlapSeconds || 900,
            databasePath: dbPathField.text.trim(),
            theme: controller.theme
        };
    }

    function save() {
        controller.saveSettings(buildMap());
        page.load();
    }

    function check() {
        page.connectionMessage = "Проверка подключения…";
        page.connectionOk = false;
        controller.checkConnection(buildMap());
    }

    function sync(forceFull) {
        controller.saveSettings(buildMap());
        controller.syncNow(forceFull);
    }

    Component.onCompleted: load()

    Connections {
        target: controller

        function onConnectionChecked(ok, message) {
            page.connectionOk = ok;
            page.connectionMessage = message;
        }
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.implicitHeight + 56
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: content
            x: 28
            y: 24
            width: parent.width - 56
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "Настройки"
                        color: Theme.text
                        font.pixelSize: 26
                        font.weight: Font.Bold
                    }

                    Text {
                        text: "Подключение к CRM, параметры проекта и синхронизация"
                        color: Theme.muted
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                AppButton {
                    text: "Сохранить"
                    onClicked: page.save()
                }
            }

            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: connectionLayout.implicitHeight + 40
                padding: 20

                ColumnLayout {
                    id: connectionLayout
                    anchors.fill: parent
                    spacing: 8

                    Text {
                        text: "Подключение к CRM"
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }

                    Text {
                        text: "Ключ API CRM «МойКласс». Хранится локально в настройках приложения."
                        color: Theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "API-ключ"
                        color: Theme.muted
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        Layout.topMargin: 4
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        AppTextField {
                            id: apiKeyField
                            Layout.fillWidth: true
                            placeholderText: "Вставьте ключ API"
                            echoMode: page.showKey ? TextInput.Normal : TextInput.Password
                        }

                        PillButton {
                            text: page.showKey ? "Скрыть" : "Показать"
                            onClicked: page.showKey = !page.showKey
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Layout.topMargin: 4

                        AppButton {
                            text: controller.checkingConnection ? "Проверка…" : "Проверить подключение"
                            kind: "secondary"
                            compact: true
                            enabled: !controller.checkingConnection
                            onClicked: page.check()
                        }

                        Text {
                            text: page.connectionMessage
                            textFormat: Text.PlainText
                            visible: text.length > 0
                            color: page.connectionOk ? Theme.successText : Theme.dangerText
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    PillButton {
                        text: page.advanced ? "Скрыть дополнительные URL" : "Дополнительные URL"
                        onClicked: page.advanced = !page.advanced
                        Layout.topMargin: 4
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: page.advanced

                        Text {
                            text: "URL авторизации"
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                        AppTextField {
                            id: authUrlField
                            Layout.fillWidth: true
                            placeholderText: "https://api.moyklass.com/v1/company/auth/getToken"
                        }

                        Text {
                            text: "URL пользователей"
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                        AppTextField {
                            id: usersUrlField
                            Layout.fillWidth: true
                            placeholderText: "https://api.moyklass.com/v1/company/users"
                        }

                        Text {
                            text: "URL волонтёров"
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                        AppTextField {
                            id: managersUrlField
                            Layout.fillWidth: true
                            placeholderText: "https://api.moyklass.com/v1/company/managers"
                        }

                        Text {
                            text: "Базовый URL справочников"
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                        AppTextField {
                            id: companyApiField
                            Layout.fillWidth: true
                            placeholderText: "https://api.moyklass.com/v1/company"
                        }
                    }
                }
            }

            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: projectLayout.implicitHeight + 40
                padding: 20

                ColumnLayout {
                    id: projectLayout
                    anchors.fill: parent
                    spacing: 8

                    Text {
                        text: "Проект"
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }

                    Text {
                        text: "Участник проекта — пользователь CRM с тегом из списка или с тегом, начинающимся на префикс."
                        color: Theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "Префикс тегов"
                        color: Theme.muted
                        font.pixelSize: 11
                        Layout.topMargin: 4
                    }
                    AppTextField {
                        id: prefixField
                        Layout.fillWidth: true
                        placeholderText: "ФПГ_МБ35"
                    }

                    Text {
                        text: "Чтобы включить несколько семейств тегов, укажите общий префикс, например ФПГ_."
                        color: Theme.muted
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "Точные названия тегов (через запятую, необязательно)"
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    AppTextField {
                        id: namesField
                        Layout.fillWidth: true
                        placeholderText: "ФПГ_МБ35 Консультации, ФПГ_МБ35 Мастер-класс"
                    }

                    Text {
                        text: "Дата старта проекта"
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    AppTextField {
                        id: startDateField
                        Layout.preferredWidth: 180
                        placeholderText: "2025-02-01"
                    }
                }
            }

            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: syncLayout.implicitHeight + 40
                padding: 20

                ColumnLayout {
                    id: syncLayout
                    anchors.fill: parent
                    spacing: 8

                    Text {
                        text: "Синхронизация"
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 18

                        ColumnLayout {
                            spacing: 4
                            Text {
                                text: "Автообновление, мин"
                                color: Theme.muted
                                font.pixelSize: 11
                            }
                            AppTextField {
                                id: refreshField
                                Layout.preferredWidth: 110
                                placeholderText: "60"
                            }
                        }

                        ColumnLayout {
                            spacing: 4
                            Text {
                                text: "Срок актуальности, мин"
                                color: Theme.muted
                                font.pixelSize: 11
                            }
                            AppTextField {
                                id: ttlField
                                Layout.preferredWidth: 130
                                placeholderText: "60"
                            }
                        }

                        ColumnLayout {
                            spacing: 4
                            Text {
                                text: "Полная сверка, ч"
                                color: Theme.muted
                                font.pixelSize: 11
                            }
                            AppTextField {
                                id: fullSyncField
                                Layout.preferredWidth: 110
                                placeholderText: "24"
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                        }
                    }

                    Text {
                        text: "Путь к локальной базе"
                        color: Theme.muted
                        font.pixelSize: 11
                        Layout.topMargin: 4
                    }
                    AppTextField {
                        id: dbPathField
                        Layout.fillWidth: true
                        readOnly: true
                        color: Theme.muted
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 8

                        StatusChip {
                            status: controller.dataStatus
                            Layout.alignment: Qt.AlignVCenter
                        }

                        Text {
                            text: "Последнее обновление: " + controller.lastUpdated
                            color: Theme.muted
                            font.pixelSize: 11
                        }

                        Item {
                            Layout.fillWidth: true
                        }
                    }

                    Text {
                        text: controller.lastError
                        textFormat: Text.PlainText
                        visible: text.length > 0
                        color: Theme.dangerText
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 8

                        AppButton {
                            text: controller.syncing ? "Синхронизация…" : "Синхронизировать сейчас"
                            enabled: !controller.syncing && controller.apiKeyConfigured
                            onClicked: page.sync(false)
                        }

                        AppButton {
                            text: "Полная синхронизация"
                            kind: "secondary"
                            enabled: !controller.syncing && controller.apiKeyConfigured
                            onClicked: page.sync(true)
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        visible: controller.syncing

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 4
                            radius: 2
                            color: Theme.track
                            Rectangle {
                                width: parent.width
                                       * Math.max(0, Math.min(100, controller.syncProgress)) / 100
                                height: parent.height
                                radius: 2
                                color: Theme.accent
                            }
                        }

                        Text {
                            text: controller.syncMessage
                            color: Theme.muted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: appearanceLayout.implicitHeight + 40
                padding: 20

                ColumnLayout {
                    id: appearanceLayout
                    anchors.fill: parent
                    spacing: 8

                    Text {
                        text: "Внешний вид"
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Layout.topMargin: 4

                        PillButton {
                            text: "Тёмная тема"
                            active: controller.theme === "dark"
                            onClicked: controller.setTheme("dark")
                        }

                        PillButton {
                            text: "Светлая тема"
                            active: controller.theme === "light"
                            onClicked: controller.setTheme("light")
                        }

                        Item {
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 8
            }
        }

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
    }
}
