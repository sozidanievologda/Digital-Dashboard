import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: crmTagPopup

    property Item page

    function openWith(tags) {
        crmTagList.model = tags;
        open();
    }
    parent: Overlay.overlay
    width: 420
    implicitHeight: 500
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(Math.max(24, (parent.height - height) / 2)) : 40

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
                text: "Теги CRM"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            Text {
                text: Object.keys(page.crmTagSelection).length
                color: Theme.muted
                font.pixelSize: 10
            }

            AppButton {
                text: "Закрыть"
                kind: "ghost"
                compact: true
                onClicked: crmTagPopup.close()
            }
        }

        Text {
            text: "Изменения сохраняются в CRM «Мой Класс»."
            color: Theme.muted
            font.pixelSize: 10
            Layout.fillWidth: true
        }

        AppTextField {
            id: crmTagFilter
            Layout.fillWidth: true
            placeholderText: "Найти тег"
        }

        ListView {
            id: crmTagList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: crmTagRow
                required property int index
                required property var modelData

                readonly property bool selected: !!page.crmTagSelection[modelData.id]
                width: crmTagList.width
                height: modelData.name.toLocaleLowerCase()
                        .indexOf(crmTagFilter.text.trim().toLocaleLowerCase()) >= 0
                        ? 38 : 0
                visible: height > 0
                radius: 7
                color: tagRowHover.hovered ? Theme.track : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    Rectangle {
                        implicitWidth: 16
                        implicitHeight: 16
                        radius: 4
                        color: crmTagRow.selected ? Theme.button : "transparent"
                        border.width: 1
                        border.color: crmTagRow.selected ? Theme.button : Theme.border

                        Text {
                            anchors.centerIn: parent
                            visible: crmTagRow.selected
                            text: "✓"
                            color: Theme.buttonText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }

                    Text {
                        text: modelData.name
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        visible: modelData.project === true
                        text: "проект"
                        color: Theme.accent
                        font.pixelSize: 9
                    }
                }

                HoverHandler {
                    id: tagRowHover
                    cursorShape: Qt.PointingHandCursor
                }

                TapHandler {
                    onTapped: page.toggleCrmTag(modelData.id)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            spacing: 8

            Item {
                Layout.fillWidth: true
            }

            AppButton {
                text: "Отмена"
                kind: "secondary"
                compact: true
                onClicked: crmTagPopup.close()
            }

            AppButton {
                text: "Сохранить"
                compact: true
                enabled: !controller.participantMutationBusy
                onClicked: page.applyCrmTags()
            }
        }
    }

    onOpened: crmTagFilter.text = ""
}
