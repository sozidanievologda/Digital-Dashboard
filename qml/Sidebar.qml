import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    property int currentView: 0
    property int notificationCount: 0

    signal viewSelected(int index)
    signal commandPaletteRequested()
    signal notificationsRequested()

    implicitWidth: 236
    color: Theme.sidebar

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.borderSoft
    }

    Column {
        id: mainColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 14
        spacing: 22

        Row {
            width: parent.width
            spacing: 10

            Image {
                source: "assets/logo.png"
                sourceSize.width: 38
                sourceSize.height: 38
                width: 38
                height: 38
            }

            Column {
                width: parent.width - 48
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    width: parent.width
                    text: "Цифровой наставник"
                    color: Theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                Text {
                    width: parent.width
                    text: "Дашборд проекта"
                    color: Theme.muted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }
        }

        Rectangle {
            width: parent.width
            height: 34
            radius: 8
            color: commandHover.hovered ? Theme.track : Theme.cardAlt
            border.width: 1
            border.color: Theme.borderSoft

            Row {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Image {
                    width: 14
                    height: 14
                    anchors.verticalCenter: parent.verticalCenter
                    source: "assets/search.png"
                    opacity: 0.75
                }

                Text {
                    width: parent.width - 68
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Поиск"
                    color: Theme.muted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Ctrl+K"
                    color: Theme.muted
                    font.pixelSize: 9
                }

                ToolTip.visible: commandHover.hovered
                ToolTip.delay: 500
                ToolTip.text: "Командная палитра: разделы, действия и поиск по CRM"
            }

            HoverHandler {
                id: commandHover
                cursorShape: Qt.PointingHandCursor
            }

            TapHandler {
                onTapped: root.commandPaletteRequested()
            }
        }

        Column {
            id: navColumn
            width: parent.width
            spacing: 4

            Repeater {
                model: [
                    { label: "Дашборд", icon: "assets/dashboard.png" },
                    { label: "Участники", icon: "assets/participants.png" },
                    { label: "Настройки", icon: "assets/settings.png" }
                ]

                Rectangle {
                    id: navItem
                    width: navColumn.width
                    height: 44
                    radius: 9
                    color: root.currentView === index
                           ? Theme.chip
                           : (navHover.hovered ? Theme.track : "transparent")

                    Image {
                        x: 12
                        width: 18
                        height: 18
                        anchors.verticalCenter: parent.verticalCenter
                        source: modelData.icon
                        opacity: root.currentView === index ? 1.0 : 0.8
                    }

                    Text {
                        x: 42
                        width: parent.width - 52
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: root.currentView === index ? Theme.accent : Theme.muted
                        font.pixelSize: 13
                        font.weight: root.currentView === index ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }

                    HoverHandler {
                        id: navHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.viewSelected(index)
                    }
                }
            }
        }
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        spacing: 8

        Rectangle {
            width: parent.width
            height: 34
            radius: 8
            color: notifyHover.hovered ? Theme.track : "transparent"

            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 8

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Уведомления"
                    color: Theme.muted
                    font.pixelSize: 11
                    width: parent.width - 36
                }

                Rectangle {
                    visible: root.notificationCount > 0
                    width: Math.max(18, countLabel.implicitWidth + 10)
                    height: 18
                    radius: 9
                    color: Theme.button
                    anchors.verticalCenter: parent.verticalCenter

                    Text {
                        id: countLabel
                        anchors.centerIn: parent
                        text: root.notificationCount > 99 ? "99+" : root.notificationCount
                        color: Theme.buttonText
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                    }
                }
            }

            HoverHandler {
                id: notifyHover
                cursorShape: Qt.PointingHandCursor
            }

            TapHandler {
                onTapped: root.notificationsRequested()
            }
        }

        Text {
            width: parent.width
            text: "Обновлено: " + controller.lastUpdated
            color: Theme.muted
            font.pixelSize: 10
            wrapMode: Text.WordWrap
        }
    }
}
