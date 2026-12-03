import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property int currentView: 0
    signal viewSelected(int index)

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
                source: "assets/logo.svg"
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

        Column {
            id: navColumn
            width: parent.width
            spacing: 4

            Repeater {
                model: [
                    { label: "Дашборд", icon: "assets/dashboard.svg" },
                    { label: "Участники", icon: "assets/participants.svg" },
                    { label: "Настройки", icon: "assets/settings.svg" }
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

        StatusChip {
            status: controller.dataStatus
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
