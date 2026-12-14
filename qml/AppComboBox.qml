import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: root

    property var selectedValue: undefined

    implicitHeight: 34
    implicitWidth: 180
    font.pixelSize: 12
    textRole: "label"
    valueRole: "value"

    function syncSelectedValue() {
        if (selectedValue === undefined || selectedValue === null)
            return;
        for (let i = 0; i < count; ++i) {
            if (String(valueAt(i)) === String(selectedValue)) {
                currentIndex = i;
                return;
            }
        }
        currentIndex = -1;
    }

    onSelectedValueChanged: syncSelectedValue()
    onModelChanged: syncSelectedValue()
    Component.onCompleted: syncSelectedValue()

    contentItem: Text {
        leftPadding: 10
        rightPadding: 26
        text: root.displayText
        color: root.enabled ? Theme.text : Theme.muted
        font: root.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Text {
        x: root.width - width - 10
        y: 0
        width: 14
        height: root.height
        text: "▾"
        color: Theme.muted
        font.pixelSize: 11
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        opacity: root.enabled ? 1 : 0.4
    }

    background: Rectangle {
        radius: 8
        color: Theme.cardAlt
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Theme.accent : Theme.border
    }

    delegate: ItemDelegate {
        required property var modelData
        required property int index

        width: root.width
        height: 32
        text: modelData.label
        highlighted: root.highlightedIndex === index
        font.pixelSize: 12

        background: Rectangle {
            color: parent.highlighted ? Theme.chip : (parent.hovered ? Theme.track : "transparent")
            radius: 6
        }

        contentItem: Text {
            text: parent.text
            color: Theme.text
            font: parent.font
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            leftPadding: 8
            rightPadding: 8
        }
    }

    popup: Popup {
        y: root.height + 4
        width: root.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 300)
        padding: 4
        background: Rectangle {
            color: Theme.card
            radius: 8
            border.width: 1
            border.color: Theme.border
        }
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.delegateModel
            currentIndex: root.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
        }
    }
}
