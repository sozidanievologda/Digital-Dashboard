import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: root

    property Item page
    readonly property bool anyOpen: viewsPopup.opened || saveViewPopup.opened

    function openViews() { viewsPopup.open(); }
    function closeAll() { viewsPopup.close(); saveViewPopup.close(); }

    Popup {
        id: viewsPopup
        parent: Overlay.overlay
        width: 430
        implicitHeight: 460
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 0
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round(Math.max(30, (parent.height - height) / 2)) : 40

        background: Rectangle {
            color: Theme.card
            radius: Theme.radius
            border.width: 1
            border.color: Theme.border
        }

        contentItem: ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: "Представления"
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Закрыть"
                    kind: "ghost"
                    compact: true
                    onClicked: viewsPopup.close()
                }
            }

            Text {
                text: "Сохраняют поиск, фильтры, сортировку и набор колонок."
                color: Theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                id: viewsList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: page.views
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    required property int index
                    required property var modelData

                    width: viewsList.width
                    height: 56
                    radius: 8
                    color: viewHover.hovered ? Theme.track : "transparent"

                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.applyView(modelData)
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 1

                        Text {
                            text: modelData.name
                            color: Theme.text
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: modelData.hint || (modelData.allUsers ? "Вся CRM" : "Проект")
                            color: Theme.muted
                            font.pixelSize: 10
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: String(modelData.id).startsWith("user-")
                        text: "×"
                        color: deleteViewHover.hovered ? Theme.danger : Theme.muted
                        font.pixelSize: 16

                        HoverHandler {
                            id: deleteViewHover
                            cursorShape: Qt.PointingHandCursor
                        }

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -6
                            onClicked: page.deleteSavedView(modelData.id)
                        }
                    }

                    HoverHandler {
                        id: viewHover
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }

            AppButton {
                text: "Сохранить текущее представление"
                kind: "secondary"
                compact: true
                Layout.fillWidth: true
                onClicked: {
                    viewsPopup.close();
                    saveViewPopup.open();
                }
            }
        }
    }

    Popup {
        id: saveViewPopup
        parent: Overlay.overlay
        width: 400
        implicitHeight: saveViewContent.implicitHeight + 36
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        padding: 0
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round(Math.max(30, (parent.height - height) / 2)) : 40

        background: Rectangle {
            color: Theme.card
            radius: Theme.radius
            border.width: 1
            border.color: Theme.border
        }

        contentItem: ColumnLayout {
            id: saveViewContent
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            Text {
                text: "Новое представление"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            AppTextField {
                id: viewNameField
                Layout.fillWidth: true
                placeholderText: "Например, «Мои новые участники»"
                onAccepted: page.saveCurrentView(text)
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 8

                Item {
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Отмена"
                    kind: "secondary"
                    compact: true
                    onClicked: saveViewPopup.close()
                }

                AppButton {
                    text: "Сохранить"
                    compact: true
                    enabled: viewNameField.text.trim().length > 0
                    onClicked: page.saveCurrentView(viewNameField.text)
                }
            }
        }

        onOpened: {
            viewNameField.text = "";
            Qt.callLater(function() { viewNameField.forceActiveFocus(); });
        }
    }
}
