import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: columnsPopup

    property Item page
    parent: Overlay.overlay
    width: 360
    implicitHeight: 470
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
        id: columnsContent
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

        Text {
            text: "Колонки таблицы"
            color: Theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }

        Text {
            text: "Порядок меняется перетаскиванием разделителей в шапке."
            color: Theme.muted
            font.pixelSize: 10
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        ListView {
            id: columnList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: page.allColumns
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                required property var modelData
                width: columnList.width
                height: 34
                radius: 7
                color: columnHover.hovered ? Theme.track : "transparent"
                opacity: modelData.key === "name" ? 0.65 : 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    Rectangle {
                        implicitWidth: 16
                        implicitHeight: 16
                        radius: 4
                        color: modelData.key !== "name"
                               && !page.hiddenColumns[modelData.key]
                               ? Theme.button : "transparent"
                        border.width: 1
                        border.color: modelData.key !== "name"
                                      && !page.hiddenColumns[modelData.key]
                                      ? Theme.button : Theme.border

                        Text {
                            anchors.centerIn: parent
                            visible: modelData.key === "name"
                                     || !page.hiddenColumns[modelData.key]
                            text: "✓"
                            color: modelData.key === "name"
                                   ? Theme.muted : Theme.buttonText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }

                    Text {
                        text: modelData.fullTitle || modelData.title
                        color: Theme.text
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Text {
                        visible: modelData.key === "name"
                        text: "обязательная"
                        color: Theme.muted
                        font.pixelSize: 9
                    }
                }

                HoverHandler {
                    id: columnHover
                    cursorShape: modelData.key === "name"
                                 ? Qt.ArrowCursor : Qt.PointingHandCursor
                }

                TapHandler {
                    enabled: modelData.key !== "name"
                    onTapped: page.toggleColumn(modelData.key)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4

            AppButton {
                text: "Сбросить"
                kind: "secondary"
                compact: true
                onClicked: page.resetColumns()
            }

            Item {
                Layout.fillWidth: true
            }

            AppButton {
                text: "Готово"
                compact: true
                onClicked: columnsPopup.close()
            }
        }
    }
}
