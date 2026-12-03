import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    property bool active: false

    implicitHeight: 28
    implicitWidth: Math.max(42, labelItem.implicitWidth + 20)
    padding: 0
    hoverEnabled: true

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: 7
        color: root.active ? Theme.chip : (root.hovered ? Theme.track : "transparent")
        border.width: root.active ? 1 : 0
        border.color: Theme.border
    }

    contentItem: Text {
        id: labelItem
        text: root.text
        color: root.active ? Theme.accent : (root.hovered ? Theme.text : Theme.muted)
        font.pixelSize: 12
        font.weight: root.active ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
