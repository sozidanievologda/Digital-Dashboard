import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: tagPopup

    property Item page
    parent: Overlay.overlay
    width: 380
    implicitHeight: 440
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
                text: "Добавить тег"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            Text {
                text: "Выбрано: " + page.selectedCount
                color: Theme.muted
                font.pixelSize: 10
            }
        }

        AppTextField {
            id: tagFilterField
            Layout.fillWidth: true
            placeholderText: "Найти тег"
        }

        Text {
            text: "Тег добавляется локально и не меняет данные CRM."
            color: Theme.muted
            font.pixelSize: 10
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        ListView {
            id: tagList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: controller.tags
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                required property int index
                required property string name
                required property int tagId

                width: tagList.width
                height: name.toLocaleLowerCase().indexOf(tagFilterField.text.trim().toLocaleLowerCase()) >= 0
                        ? 36 : 0
                visible: height > 0
                radius: 7
                color: tagHover.hovered ? Theme.track : "transparent"

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    text: name
                    color: Theme.text
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }

                HoverHandler {
                    id: tagHover
                    cursorShape: Qt.PointingHandCursor
                }

                TapHandler {
                    onTapped: page.assignTag(tagId)
                }
            }
        }

        AppButton {
            text: "Отмена"
            kind: "secondary"
            compact: true
            Layout.fillWidth: true
            onClicked: tagPopup.close()
        }
    }

    onOpened: tagFilterField.text = ""
}
