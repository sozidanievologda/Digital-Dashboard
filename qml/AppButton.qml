import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    property string kind: "primary"
    property bool compact: false

    implicitHeight: compact ? 30 : 38
    implicitWidth: Math.max(compact ? 54 : 84, labelItem.implicitWidth + (compact ? 20 : 32))
    padding: 0
    hoverEnabled: true
    opacity: enabled ? 1.0 : 0.45

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: 8
        color: {
            if (!root.enabled)
                return Theme.track;
            if (root.kind === "primary")
                return root.down ? Qt.darker(Theme.buttonHover, 1.05)
                                 : root.hovered ? Theme.buttonHover : Theme.button;
            if (root.kind === "danger")
                return root.down ? Qt.darker(Theme.dangerBg, 1.08)
                                 : root.hovered ? Qt.lighter(Theme.dangerBg, 1.12) : Theme.dangerBg;
            if (root.kind === "secondary")
                return root.down ? Theme.track : root.hovered ? Theme.track : Theme.cardAlt;
            if (root.kind === "ghost")
                return root.hovered ? Theme.track : "transparent";
            return Theme.button;
        }
        border.width: root.kind === "secondary" ? 1 : (root.activeFocus ? 2 : 0)
        border.color: root.activeFocus ? Theme.accent : Theme.border
    }

    contentItem: Text {
        id: labelItem
        text: root.text
        color: {
            if (!root.enabled)
                return Theme.muted;
            if (root.kind === "primary")
                return Theme.buttonText;
            if (root.kind === "danger")
                return Theme.dangerText;
            if (root.kind === "ghost")
                return root.hovered ? Theme.text : Theme.muted;
            return Theme.text;
        }
        font.pixelSize: root.compact ? 12 : 13
        font.weight: root.kind === "primary" ? Font.DemiBold : Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
