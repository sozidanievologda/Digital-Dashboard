import QtQuick

Rectangle {
    id: root

    property int padding: 18
    default property alias contentData: contentItem.data

    color: Theme.card
    radius: Theme.radius
    border.width: 1
    border.color: Theme.borderSoft

    Item {
        id: contentItem
        anchors.fill: parent
        anchors.margins: root.padding
    }
}
