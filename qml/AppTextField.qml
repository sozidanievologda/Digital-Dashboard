import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: root

    implicitHeight: 38
    leftPadding: 12
    rightPadding: 12
    topPadding: 0
    bottomPadding: 0
    color: Theme.text
    placeholderTextColor: Theme.muted
    selectionColor: Theme.accentStrong
    selectedTextColor: Theme.contrastText
    font.pixelSize: 13
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true

    HoverHandler {
        cursorShape: Qt.IBeamCursor
    }

    background: Rectangle {
        radius: 8
        color: Theme.cardAlt
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Theme.accent : Theme.border
    }
}
