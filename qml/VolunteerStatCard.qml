import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Card {
    id: root

    property int total: 0
    property int allTotal: 0
    property int newLast30Days: 0
    property var monthly: []
    readonly property int barSpacing: 3

    implicitHeight: 128

    readonly property var monthNames: [
        "янв", "фев", "мар", "апр", "май", "июн",
        "июл", "авг", "сен", "окт", "ноя", "дек"
    ]
    readonly property int maxMonthly: {
        let maximum = 0;
        for (let i = 0; i < monthly.length; ++i)
            maximum = Math.max(maximum, Number(monthly[i].count) || 0);
        return Math.max(1, maximum);
    }

    function monthLabel(iso) {
        const parts = String(iso || "").split("-");
        if (parts.length < 2)
            return String(iso || "");
        const month = monthNames[Number(parts[1]) - 1] || parts[1];
        return month + " " + parts[0].slice(2);
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 2

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "Волонтёры"
                color: Theme.muted
                font.pixelSize: 12
                font.weight: Font.Medium
                Layout.fillWidth: true
            }

            Rectangle {
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: 4
                color: Theme.success
            }
        }

        Text {
            text: root.total
            color: Theme.text
            font.pixelSize: 30
            font.weight: Font.Bold
            Layout.fillWidth: true
        }

        Text {
            text: "из " + root.allTotal + " · новых за 30 дней: " + root.newLast30Days
            color: Theme.muted
            font.pixelSize: 11
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        Row {
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            spacing: root.barSpacing

            Repeater {
                model: root.monthly

                Rectangle {
                    required property var modelData

                    readonly property int value: Number(modelData.count) || 0
                    readonly property int barCount: Math.max(1, root.monthly.length)

                    width: Math.max(2, (parent.width - root.barSpacing * (barCount - 1)) / barCount)
                    height: value > 0
                            ? Math.max(2, 22 * value / root.maxMonthly)
                            : 2
                    anchors.bottom: parent.bottom
                    radius: 2
                    color: value > 0 ? Theme.accent : Theme.track

                    HoverHandler {
                        id: barHover
                    }

                    ToolTip.visible: barHover.hovered
                    ToolTip.text: root.monthLabel(modelData.date) + ": " + value
                    ToolTip.delay: 250
                }
            }
        }
    }
}
