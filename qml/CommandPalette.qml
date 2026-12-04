import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: root

    property var actions: []
    property var items: []
    property int currentIndex: -1

    signal participantActivated(int id)
    signal searchAllRequested(string query)

    parent: Overlay.overlay
    width: Math.min(620, parent ? parent.width - 96 : 620)
    implicitHeight: Math.min(460, parent ? parent.height - 120 : 460)
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(Math.max(48, parent.height * 0.14)) : 64

    function openPalette() {
        root.open();
        input.text = "";
        root.rebuild(true);
        Qt.callLater(function() { input.forceActiveFocus(); });
    }

    function rebuild(withPeople) {
        if (!input || !actionList)
            return;
        const query = input.text.trim();
        const needle = query.toLocaleLowerCase();
        const result = [];

        for (let i = 0; i < root.actions.length; ++i) {
            const action = root.actions[i];
            const haystack = (action.label + " " + (action.keywords || "")
                              + " " + (action.category || "")).toLocaleLowerCase();
            if (needle.length === 0 || haystack.indexOf(needle) >= 0)
                result.push(action);
        }

        if (withPeople && needle.length >= 2) {
            const people = controller.quickSearch(query, 6);
            for (let i = 0; i < people.length; ++i) {
                const person = people[i];
                const details = [];
                if (person.city)
                    details.push(person.city);
                if (person.contacts)
                    details.push(person.contacts);
                if (person.tags)
                    details.push(person.tags);
                if (person.notesCount > 0)
                    details.push("заметок: " + person.notesCount);
                result.push({
                    category: person.isProject ? "Проект" : "CRM",
                    label: person.name,
                    hint: details.join(" · "),
                    keywords: person.contacts + " " + person.tags,
                    run: function() { root.participantActivated(person.id); }
                });
            }
        }

        if (query.length > 0) {
            result.push({
                category: "Поиск",
                label: "Искать «" + query + "» во всей CRM",
                hint: "Enter",
                keywords: query,
                run: function() { root.searchAllRequested(query); }
            });
        }

        root.items = result;
        root.currentIndex = result.length > 0 ? 0 : -1;
        actionList.positionViewAtBeginning();
    }

    function move(delta) {
        if (root.items.length === 0)
            return;
        root.currentIndex = (root.currentIndex + delta + root.items.length) % root.items.length;
        actionList.positionViewAtIndex(root.currentIndex, ListView.Contain);
    }

    function runAt(index) {
        if (index < 0 || index >= root.items.length)
            return;
        const action = root.items[index];
        root.close();
        if (action.run)
            action.run();
    }

    onActionsChanged: rebuild(true)
    onOpened: rebuild(true)

    background: Rectangle {
        color: Theme.card
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            Layout.bottomMargin: 10
            spacing: 9

            Image {
                source: "assets/search.png"
                sourceSize.width: 16
                sourceSize.height: 16
                opacity: 0.7
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
            }

            AppTextField {
                id: input
                Layout.fillWidth: true
                placeholderText: "Команда, раздел или участник…"
                onTextChanged: {
                    root.rebuild(false);
                    peopleTimer.restart();
                }

                Keys.onDownPressed: root.move(1)
                Keys.onUpPressed: root.move(-1)
                Keys.onReturnPressed: root.runAt(root.currentIndex)
                Keys.onEnterPressed: root.runAt(root.currentIndex)
                Keys.onEscapePressed: root.close()
            }

            Text {
                text: "Ctrl+K"
                color: Theme.muted
                font.pixelSize: 10
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSoft
        }

        ListView {
            id: actionList
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 120
            clip: true
            model: root.items
            currentIndex: root.currentIndex
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                required property int index
                required property var modelData

                width: actionList.width
                height: 50
                radius: 8
                color: index === root.currentIndex
                       ? Theme.chip
                       : (rowHover.hovered ? Theme.track : "transparent")

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10

                    Text {
                        text: modelData.category || "Действие"
                        color: Theme.muted
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        Layout.preferredWidth: 86
                        elide: Text.ElideRight
                    }

                    Text {
                        text: modelData.label
                        color: Theme.text
                        font.pixelSize: 13
                        font.weight: index === root.currentIndex ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        text: modelData.hint || ""
                        color: Theme.muted
                        font.pixelSize: 10
                        elide: Text.ElideRight
                        Layout.maximumWidth: 200
                    }
                }

                HoverHandler {
                    id: rowHover
                    cursorShape: Qt.PointingHandCursor
                }

                TapHandler {
                    onTapped: {
                        root.currentIndex = index;
                        root.runAt(index);
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.margins: 10
            text: root.items.length === 0
                  ? "Ничего не найдено"
                  : "↑ ↓ — выбор, Enter — выполнить, Esc — закрыть"
            color: Theme.muted
            font.pixelSize: 10
            horizontalAlignment: Text.AlignHCenter
        }
    }

    Timer {
        id: peopleTimer
        interval: 180
        onTriggered: root.rebuild(true)
    }
}
