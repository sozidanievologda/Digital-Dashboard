import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: root

    property string title: "Подтвердите действие"
    property string text: ""
    property string confirmText: "Подтвердить"
    property string cancelText: "Отмена"
    property bool danger: false

    signal confirmed()

    parent: Overlay.overlay
    width: 430
    implicitHeight: content.implicitHeight + 40
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    padding: 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0

    function ask(dialogTitle, dialogText, dialogConfirmText, isDanger) {
        root.title = dialogTitle || "Подтвердите действие";
        root.text = dialogText || "";
        root.confirmText = dialogConfirmText || "Подтвердить";
        root.danger = !!isDanger;
        root.open();
    }

    background: Rectangle {
        color: Theme.card
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 20
        spacing: 10

        Text {
            text: root.title
            color: Theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Text {
            text: root.text
            textFormat: Text.PlainText
            color: Theme.muted
            font.pixelSize: 12
            lineHeight: 1.25
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 8

            Item {
                Layout.fillWidth: true
            }

            AppButton {
                text: root.cancelText
                kind: "secondary"
                onClicked: root.close()
            }

            AppButton {
                text: root.confirmText
                kind: root.danger ? "danger" : "primary"
                onClicked: {
                    root.close();
                    root.confirmed();
                }
            }
        }
    }
}
