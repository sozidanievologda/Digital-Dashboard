import QtQuick

Rectangle {
    id: root

    property string text: ""
    property string placeholderText: "дд.мм.гггг"
    signal clicked()

    implicitWidth: 112
    implicitHeight: 34
    radius: 8
    color: Theme.cardAlt
    border.width: 1
    border.color: hover.hovered ? Theme.border : Theme.borderSoft

    Text {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        verticalAlignment: Text.AlignVCenter
        text: root.text.length > 0 ? root.text : root.placeholderText
        color: root.text.length > 0 ? Theme.text : Theme.muted
        font.pixelSize: 12
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.PointingHandCursor
    }

    TapHandler {
        onTapped: root.clicked()
    }
}
