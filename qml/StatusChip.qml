import QtQuick

Rectangle {
    id: root

    property string status: "empty"

    readonly property string label: {
        if (root.status === "live")
            return "Данные актуальны";
        if (root.status === "stale")
            return "Данные устарели";
        if (root.status === "error")
            return "Ошибка синхронизации";
        return "Нет данных";
    }

    readonly property color dotColor: {
        if (root.status === "live")
            return Theme.success;
        if (root.status === "stale")
            return Theme.warning;
        if (root.status === "error")
            return Theme.danger;
        return Theme.muted;
    }

    readonly property color chipColor: {
        if (root.status === "live")
            return Theme.successBg;
        if (root.status === "stale")
            return Theme.warningBg;
        if (root.status === "error")
            return Theme.dangerBg;
        return Theme.track;
    }

    readonly property color textColor: {
        if (root.status === "live")
            return Theme.successText;
        if (root.status === "stale")
            return Theme.warningText;
        if (root.status === "error")
            return Theme.dangerText;
        return Theme.muted;
    }

    implicitWidth: row.implicitWidth + 22
    implicitHeight: 28
    radius: 14
    color: root.chipColor

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 7

        Rectangle {
            width: 7
            height: 7
            radius: 3.5
            color: root.dotColor
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            text: root.label
            color: root.textColor
            font.pixelSize: 11
            font.weight: Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
