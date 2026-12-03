import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: page
    objectName: "dashboardPage"

    signal navigateSettings()

    property var chartData: ({})
    property string period: "30d"
    property string group: "day"

    function formatNumber(value) {
        const number = Math.round(Number(value));
        return number.toString().replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    }

    function reloadChart() {
        chartData = controller.history(period, group);
    }

    function chartNote() {
        if (!chartData)
            return "";
        if (chartData.source === "tags") {
            return group === "month"
                ? "Столбцы показывают новых участников по выбранным тегам. История рассчитана по датам создания карточек в CRM и является оценкой."
                : "История по выбранным тегам рассчитана по датам создания карточек в CRM и является оценкой.";
        }
        if (chartData.approximate) {
            return group === "month"
                ? "Столбцы показывают новых участников за месяц. История до первого сбора данных рассчитана по датам создания карточек и является оценкой."
                : "Часть истории до первого сбора данных рассчитана по датам создания карточек в CRM и является оценкой.";
        }
        return "";
    }

    function addTag() {
        if (controller.addTag(tagInput.text))
            tagInput.text = "";
    }

    Component.onCompleted: reloadChart()
    onPeriodChanged: reloadChart()
    onGroupChanged: reloadChart()

    Connections {
        target: controller
        function onDataRevisionChanged() {
            page.reloadChart();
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
            spacing: 18

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "Дашборд"
                        color: Theme.text
                        font.pixelSize: 26
                        font.weight: Font.Bold
                    }

                    Text {
                        text: "Участники проекта «Цифровой наставник» и динамика вовлечения"
                        color: Theme.muted
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                StatusChip {
                    status: controller.dataStatus
                    Layout.alignment: Qt.AlignVCenter
                }

                AppButton {
                    text: controller.syncing ? "Обновление…" : "Обновить"
                    enabled: !controller.syncing && controller.apiKeyConfigured
                    onClicked: controller.syncNow(false)
                    Layout.alignment: Qt.AlignVCenter
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: controller.syncing

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 4
                    radius: 2
                    color: Theme.track

                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(100, controller.syncProgress)) / 100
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

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: noKeyRow.implicitHeight + 24
                radius: 10
                color: Theme.warningBg
                border.width: 1
                border.color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.35)
                visible: !controller.apiKeyConfigured

                RowLayout {
                    id: noKeyRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    Text {
                        text: "Укажите API-ключ CRM «МойКласс» в настройках, чтобы загрузить данные проекта."
                        color: Theme.warningText
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    AppButton {
                        text: "Открыть настройки"
                        kind: "secondary"
                        compact: true
                        onClicked: page.navigateSettings()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: emptyRow.implicitHeight + 24
                radius: 10
                color: Theme.warningBg
                border.width: 1
                border.color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.35)
                visible: controller.apiKeyConfigured
                         && (controller.dataStatus === "empty" || controller.dataStatus === "error")

                RowLayout {
                    id: emptyRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    Text {
                        text: controller.dataStatus === "error"
                              ? "Не удалось загрузить данные. Проверьте настройки подключения и повторите синхронизацию."
                              : "Данных пока нет. Загрузите участников из CRM, чтобы построить дашборд."
                        color: Theme.warningText
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    AppButton {
                        text: "Синхронизировать"
                        kind: "secondary"
                        compact: true
                        enabled: !controller.syncing
                        onClicked: controller.syncNow(false)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 18

                StatCard {
                    Layout.fillWidth: true
                    title: "Участники проекта"
                    value: page.formatNumber(controller.projectUsers)
                    hint: "по выбранным активностям"
                    accent: Theme.accent
                }

                StatCard {
                    Layout.fillWidth: true
                    title: "Волонтёры"
                    value: page.formatNumber(controller.volunteers)
                    hint: "в CRM"
                    accent: Theme.success
                }

                StatCard {
                    Layout.fillWidth: true
                    title: "Всего в CRM"
                    value: page.formatNumber(controller.totalUsers)
                    hint: "пользователей"
                    accent: Theme.warning
                }

                StatCard {
                    Layout.fillWidth: true
                    title: "Активности"
                    value: controller.selectedTagCount + " / " + controller.totalTagCount
                    hint: "выбрано тегов"
                    accent: Theme.accentStrong
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 430
                spacing: 18

                Card {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    padding: 20

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Text {
                                text: "Динамика вовлечения"
                                color: Theme.text
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Text {
                                text: "обновлено " + controller.lastUpdated
                                color: Theme.muted
                                font.pixelSize: 10
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            PillButton {
                                text: "7д"
                                active: page.period === "7d"
                                onClicked: page.period = "7d"
                            }
                            PillButton {
                                text: "30д"
                                active: page.period === "30d"
                                onClicked: page.period = "30d"
                            }
                            PillButton {
                                text: "90д"
                                active: page.period === "90d"
                                onClicked: page.period = "90d"
                            }
                            PillButton {
                                text: "12м"
                                active: page.period === "12m"
                                onClicked: page.period = "12m"
                            }
                            PillButton {
                                text: "всё"
                                active: page.period === "all"
                                onClicked: page.period = "all"
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 8
                            }

                            PillButton {
                                text: "Дни"
                                active: page.group === "day"
                                onClicked: page.group = "day"
                            }
                            PillButton {
                                text: "Месяцы"
                                active: page.group === "month"
                                onClicked: page.group = "month"
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            StackLayout {
                                anchors.fill: parent
                                currentIndex: page.group === "month" ? 1 : 0

                                LineChart {
                                    points: page.chartData.pensioners || []
                                }

                                BarChart {
                                    points: page.chartData.pensioners || []
                                }
                            }
                        }

                        Text {
                            text: page.chartNote()
                            visible: text.length > 0
                            color: Theme.warningText
                            font.pixelSize: 10
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Card {
                    Layout.preferredWidth: 340
                    Layout.fillHeight: true
                    padding: 18

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                text: "Активности проекта"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Text {
                                text: controller.selectedTagCount + " / " + controller.totalTagCount
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            PillButton {
                                text: controller.allTagsSelected ? "Снять" : "Все"
                                active: controller.allTagsSelected
                                onClicked: controller.setAllTagsSelected(!controller.allTagsSelected)
                            }
                        }

                        ListView {
                            id: tagList
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 1
                            model: controller.tags
                            ScrollBar.vertical: ScrollBar {}

                            delegate: Item {
                                id: tagRow

                                required property int tagId
                                required property string name
                                required property int users
                                required property bool custom
                                required property bool selected

                                width: tagList.width
                                height: 34

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 6
                                    color: tagHover.hovered ? Theme.track : "transparent"
                                }

                                Rectangle {
                                    x: 0
                                    width: 18
                                    height: 18
                                    radius: 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: tagRow.selected ? Theme.accentStrong : "transparent"
                                    border.width: 1
                                    border.color: tagRow.selected ? Theme.accentStrong : Theme.border

                                    Text {
                                        anchors.centerIn: parent
                                        text: "✓"
                                        color: Theme.contrastText
                                        font.pixelSize: 12
                                        font.weight: Font.Bold
                                        visible: tagRow.selected
                                    }
                                }

                                Text {
                                    x: 28
                                    width: parent.width - 28 - 52 - (tagRow.custom ? 20 : 0)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: tagRow.name
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }

                                Text {
                                    x: parent.width - 46 - (tagRow.custom ? 20 : 0)
                                    width: 40
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: tagRow.users
                                    color: Theme.muted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignRight
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton
                                    onClicked: controller.setTagSelected(tagRow.tagId, !tagRow.selected)
                                }

                                Item {
                                    visible: tagRow.custom
                                    x: parent.width - 20
                                    width: 18
                                    height: 18
                                    anchors.verticalCenter: parent.verticalCenter

                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        color: removeHover.hovered ? Theme.danger : Theme.muted
                                        font.pixelSize: 15
                                    }

                                    HoverHandler {
                                        id: removeHover
                                        cursorShape: Qt.PointingHandCursor
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: controller.removeTag(tagRow.tagId)
                                    }
                                }

                                HoverHandler {
                                    id: tagHover
                                    cursorShape: Qt.PointingHandCursor
                                }
                            }
                        }

                        Text {
                            visible: controller.totalTagCount === 0
                            text: "Активности появятся после первой синхронизации с CRM."
                            color: Theme.muted
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            AppTextField {
                                id: tagInput
                                Layout.fillWidth: true
                                placeholderText: "Добавить тег из CRM"
                                onAccepted: page.addTag()
                            }

                            AppButton {
                                text: "Добавить"
                                compact: true
                                onClicked: page.addTag()
                            }
                        }

                        Text {
                            text: "Тег должен уже существовать в CRM и быть загруженным."
                            color: Theme.muted
                            font.pixelSize: 10
                            wrapMode: Text.WordWrap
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
