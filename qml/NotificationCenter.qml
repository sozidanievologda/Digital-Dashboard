import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: root

    property int unread: 0

    parent: Overlay.overlay
    width: 390
    implicitHeight: 430
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 0
    x: 248
    y: parent ? Math.max(16, parent.height - height - 20) : 0

    function push(message, error) {
        if (!message || message.length === 0)
            return;

        const now = new Date();
        history.insert(0, {
            message: message,
            error: !!error,
            time: Qt.formatTime(now, "HH:mm"),
            day: Qt.formatDate(now, "dd.MM")
        });
        while (history.count > 60)
            history.remove(history.count - 1);
        if (!root.opened)
            root.unread += 1;
    }

    function clearAll() {
        history.clear();
        root.unread = 0;
    }

    onOpened: root.unread = 0

    background: Rectangle {
        color: Theme.card
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 14
            Layout.bottomMargin: 10
            spacing: 8

            Text {
                text: "Уведомления"
                color: Theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            AppButton {
                text: "Очистить"
                kind: "ghost"
                compact: true
                enabled: history.count > 0
                onClicked: root.clearAll()
            }

            AppButton {
                text: "Закрыть"
                kind: "secondary"
                compact: true
                onClicked: root.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSoft
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                model: history
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    required property int index
                    required property string message
                    required property bool error
                    required property string time
                    required property string day

                    width: list.width
                    height: 62

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 6
                        radius: 8
                        color: rowHover.hovered ? Theme.track : "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 9

                            Rectangle {
                                Layout.preferredWidth: 7
                                Layout.preferredHeight: 7
                                radius: 4
                                color: error ? Theme.danger : Theme.success
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 4
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    text: message
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: day + " · " + time
                                    color: Theme.muted
                                    font.pixelSize: 10
                                }
                            }
                        }

                        HoverHandler {
                            id: rowHover
                        }
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 10
                        width: 16
                        height: 16
                        radius: 8
                        color: dismissHover.hovered ? Theme.track : "transparent"
                        visible: rowHover.hovered

                        Text {
                            anchors.centerIn: parent
                            text: "×"
                            color: Theme.muted
                            font.pixelSize: 14
                        }

                        HoverHandler {
                            id: dismissHover
                            cursorShape: Qt.PointingHandCursor
                        }

                        TapHandler {
                            onTapped: history.remove(index)
                        }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: history.count === 0
                text: "Пока нет уведомлений"
                color: Theme.muted
                font.pixelSize: 12
            }
        }
    }

    ListModel {
        id: history
    }
}
