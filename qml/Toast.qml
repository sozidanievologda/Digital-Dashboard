import QtQuick
import QtQuick.Layouts

Item {
    id: root

    property string message: ""
    property bool isError: false

    width: box.width
    height: box.height
    visible: false
    opacity: 0

    function show(text, error) {
        root.message = text;
        root.isError = !!error;
        root.visible = true;
        root.opacity = 1;
        hideTimer.restart();
    }

    Behavior on opacity {
        NumberAnimation { duration: 180 }
    }

    onOpacityChanged: {
        if (opacity === 0)
            visible = false;
    }

    Timer {
        id: hideTimer
        interval: 4500
        onTriggered: root.opacity = 0
    }

    Rectangle {
        id: box
        width: Math.min(560, Math.max(250, label.implicitWidth + 48))
        height: Math.max(44, label.implicitHeight + 22)
        radius: 10
        color: root.isError ? Theme.dangerBg : Theme.card
        border.width: 1
        border.color: root.isError ? Theme.danger : Theme.borderSoft

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 9

            Rectangle {
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: 4
                color: root.isError ? Theme.danger : Theme.success
                Layout.alignment: Qt.AlignVCenter
            }

            Text {
                id: label
                text: root.message
                textFormat: Text.PlainText
                color: root.isError ? Theme.dangerText : Theme.text
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
            }
        }
    }
}
