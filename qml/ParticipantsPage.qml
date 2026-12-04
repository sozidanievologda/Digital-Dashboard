import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: page
    objectName: "participantsPage"

    property bool detailOpen: false
    property int detailUserId: 0
    property var detail: ({})
    property int editingNoteId: -1
    property int pendingDeleteNoteId: -1
    property string pendingDeleteNoteBody: ""
    property string pendingDeleteNoteAuthor: ""
    property var undoNote: null
    property bool undoVisible: false

    onVisibleChanged: {
        if (!visible && detailOpen)
            closeParticipant();
    }

    function openParticipant(id) {
        detailUserId = id;
        detail = controller.participantDetail(id);
        editingNoteId = -1;
        noteInput.text = "";
        undoVisible = false;
        undoNote = null;
        detailOpen = detail.id !== undefined;
    }

    function closeParticipant() {
        detailOpen = false;
        editingNoteId = -1;
        noteInput.text = "";
        undoVisible = false;
        undoNote = null;
    }

    function applyExternalSearch(value) {
        if (searchField.text === value) {
            controller.setSearch(value);
            return;
        }
        searchField.text = value;
        searchTimer.stop();
        controller.setSearch(value);
    }

    function focusSearch() {
        searchField.forceActiveFocus();
        searchField.selectAll();
    }

    function openExport() {
        if (controller.participantTotal > 0)
            saveDialog.open();
    }

    function refreshDetail() {
        detail = controller.participantDetail(detailUserId);
    }

    function addOrUpdateNote() {
        const body = noteInput.text.trim();
        if (body.length === 0)
            return;

        let ok = false;
        if (editingNoteId >= 0)
            ok = controller.updateParticipantNote(editingNoteId, body);
        else
            ok = controller.addParticipantNote(detailUserId, body);

        if (ok) {
            noteInput.text = "";
            editingNoteId = -1;
            refreshDetail();
        }
    }

    function editNote(note) {
        editingNoteId = note.id;
        noteInput.text = note.body;
        noteInput.forceActiveFocus();
    }

    function cancelEditNote() {
        editingNoteId = -1;
        noteInput.text = "";
    }

    function requestDeleteNote(note) {
        pendingDeleteNoteId = note.id;
        pendingDeleteNoteBody = note.body;
        pendingDeleteNoteAuthor = note.author;
        deleteNoteDialog.open();
    }

    function confirmDeleteNote() {
        if (pendingDeleteNoteId < 0)
            return;

        if (controller.deleteParticipantNote(pendingDeleteNoteId)) {
            undoNote = { body: pendingDeleteNoteBody, author: pendingDeleteNoteAuthor };
            undoVisible = true;
            undoTimeout.restart();
            if (editingNoteId === pendingDeleteNoteId)
                cancelEditNote();
            refreshDetail();
        }

        pendingDeleteNoteId = -1;
        pendingDeleteNoteBody = "";
        pendingDeleteNoteAuthor = "";
        deleteNoteDialog.close();
    }

    function undoDeleteNote() {
        if (!undoNote)
            return;

        if (controller.restoreParticipantNote(detailUserId, undoNote.author, undoNote.body)) {
            undoVisible = false;
            undoNote = null;
            undoTimeout.stop();
            refreshDetail();
        }
    }

    readonly property var columns: {
        const base = [
            { key: "name", title: "ФИО", weight: 2.6 },
            { key: "city", title: "Город", weight: 1.25 },
            { key: "age", title: "Возраст", weight: 0.75, align: Text.AlignRight },
            { key: "sex", title: "Пол", weight: 1.0 },
            { key: "status", title: "Статус клиента", weight: 1.35 },
            { key: "advSource", title: "Источник", weight: 1.25 },
            { key: "tags", title: "Теги", weight: 1.9 },
            { key: "notes", title: "Заметки", weight: 0.75, align: Text.AlignCenter }
        ];
        if (controller.searchAllUsers)
            base.splice(1, 0, { key: "isProject", title: "В проекте", weight: 0.85,
                                align: Text.AlignCenter });
        return base;
    }

    readonly property real totalWeight: {
        let total = 0;
        for (let i = 0; i < columns.length; ++i)
            total += columns[i].weight;
        return total || 1;
    }

    function formatNumber(value) {
        const number = Math.round(Number(value));
        return number.toString().replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    }

    function cellValue(item, key) {
        if (key === "age")
            return item.age >= 0 ? item.age : "—";
        if (key === "activities")
            return item.activitiesCount;
        if (key === "tags")
            return item.tagsText.length > 0 ? item.tagsText : "—";
        if (key === "notes")
            return item.notesCount > 0 ? item.notesCount : "—";
        if (key === "isProject")
            return item.isProject ? "Да" : "Нет";
        const value = item[key];
        return value === undefined || value === null || value === "" ? "—" : value;
    }

    function cellText(item, key) {
        const value = String(page.cellValue(item, key));
        if (key === "name" || key === "city" || key === "tags")
            return controller.highlight(value, Theme.highlight);
        return value;
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 28
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    text: controller.searchAllUsers ? "Пользователи CRM" : "Участники"
                    color: Theme.text
                    font.pixelSize: 26
                    font.weight: Font.Bold
                }

                Text {
                    text: controller.searchAllUsers
                          ? page.formatNumber(controller.participantTotal) + " пользователей в локальной базе CRM"
                          : page.formatNumber(controller.participantTotal) + " человек по выбранным активностям"
                    color: Theme.muted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                spacing: 4

                PillButton {
                    text: "Только проект"
                    active: !controller.searchAllUsers
                    onClicked: controller.setSearchAllUsers(false)
                    ToolTip.visible: hovered
                    ToolTip.text: "Искать только среди участников проекта"
                }

                PillButton {
                    text: "Вся CRM"
                    active: controller.searchAllUsers
                    onClicked: controller.setSearchAllUsers(true)
                    ToolTip.visible: hovered
                    ToolTip.text: "Искать по всем пользователям в локальной базе CRM"
                }
            }

            AppTextField {
                id: searchField
                objectName: "participantSearch"
                Layout.preferredWidth: 250
                placeholderText: controller.searchAllUsers
                                 ? "Вся CRM: ФИО, контакты, теги"
                                 : "ФИО, телефон, email, город, теги"
                onTextChanged: searchTimer.restart()
            }

            AppButton {
                text: "Экспорт CSV"
                kind: "secondary"
                enabled: controller.participantTotal > 0
                onClicked: saveDialog.open()
            }
        }

        Card {
            id: tableCard
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: 0

            readonly property real tableWidth: width - 32

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 42

                    Row {
                        x: 16
                        width: tableCard.tableWidth
                        height: parent.height

                        Repeater {
                            model: page.columns

                            Item {
                                required property int index
                                required property var modelData

                                width: tableCard.tableWidth * modelData.weight / page.totalWeight
                                height: parent.height

                                Text {
                                    x: 8
                                    width: parent.width - 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.title
                                    color: Theme.muted
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    horizontalAlignment: modelData.align !== undefined
                                                         ? modelData.align : Text.AlignLeft
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.borderSoft
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ListView {
                        id: participantList
                        anchors.fill: parent
                        clip: true
                        model: controller.participants
                        boundsBehavior: Flickable.StopAtBounds
                        cacheBuffer: 800
                        ScrollBar.vertical: ScrollBar {}

                        delegate: Item {
                            id: participantRow

                            required property int index
                            required property string name
                            required property int participantId
                            required property string city
                            required property int age
                            required property string ageGroup
                            required property string sex
                            required property string status
                            required property string advSource
                            required property string createSource
                            required property string tagsText
                            required property string contactText
                            required property int activitiesCount
                            required property int notesCount
                            required property bool isProject

                            width: participantList.width
                            height: 46

                            Rectangle {
                                anchors.fill: parent
                                color: participantRow.index % 2 === 1
                                       ? Theme.cardAlt : "transparent"
                            }

                            Rectangle {
                                anchors.fill: parent
                                color: Theme.track
                                opacity: rowHover.hovered ? 0.45 : 0
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                height: 1
                                color: Theme.borderSoft
                                opacity: 0.7
                            }

                            HoverHandler {
                                id: rowHover
                                cursorShape: Qt.PointingHandCursor
                            }

                            TapHandler {
                                onTapped: page.openParticipant(participantRow.participantId)
                            }

                            Row {
                                x: 16
                                width: tableCard.tableWidth
                                height: parent.height

                                Repeater {
                                    model: page.columns

                                    Item {
                                        required property int index
                                        required property var modelData

                                        width: tableCard.tableWidth * modelData.weight
                                               / page.totalWeight
                                        height: parent.height

                                        HoverHandler {
                                            id: cellHover
                                        }

                                        ToolTip.visible: cellHover.hovered
                                                         && ((modelData.key === "tags"
                                                              && participantRow.tagsText.length > 0)
                                                             || (modelData.key === "name"
                                                                 && participantRow.contactText.length > 0))
                                        ToolTip.text: modelData.key === "tags"
                                                      ? "Активности проекта: "
                                                        + participantRow.activitiesCount + "\n"
                                                        + participantRow.tagsText
                                                      : participantRow.contactText
                                        ToolTip.delay: 350

                                        Text {
                                            x: 8
                                            width: parent.width - 16
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: page.cellText(participantRow, modelData.key)
                                            textFormat: (modelData.key === "name"
                                                         || modelData.key === "city"
                                                         || modelData.key === "tags")
                                                        ? Text.RichText : Text.PlainText
                                            color: modelData.key === "name"
                                                   ? Theme.text
                                                   : modelData.key === "isProject"
                                                     ? (participantRow.isProject
                                                        ? Theme.successText : Theme.muted)
                                                     : Theme.muted
                                            font.pixelSize: 12
                                            font.weight: modelData.key === "name"
                                                         ? Font.Medium : Font.Normal
                                            elide: Text.ElideRight
                                            horizontalAlignment: modelData.align !== undefined
                                                                 ? modelData.align : Text.AlignLeft
                                        }
                                    }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 6
                        visible: controller.participantTotal === 0

                        Text {
                            text: controller.searchAllUsers
                                  ? "Пользователи не найдены"
                                  : "Участники не найдены"
                            color: Theme.text
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            Layout.alignment: Qt.AlignHCenter
                        }

                        Text {
                            text: controller.searchAllUsers
                                  ? "Попробуйте изменить поисковый запрос"
                                  : controller.selectedTagCount === 0
                                    ? "Выберите активности на дашборде"
                                    : controller.outsideProjectMatches > 0
                                      ? "В CRM найдено " + page.formatNumber(controller.outsideProjectMatches)
                                        + " человек с таким ФИО, но они не входят в проект"
                                      : searchField.text.length > 0
                                        ? "Попробуйте изменить поисковый запрос"
                                        : "В локальной базе пока нет участников. Синхронизируйте данные из CRM."
                            color: Theme.muted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            Layout.maximumWidth: 420
                            Layout.alignment: Qt.AlignHCenter
                        }

                        AppButton {
                            visible: !controller.searchAllUsers
                                     && controller.outsideProjectMatches > 0
                            text: "Показать всю CRM"
                            kind: "secondary"
                            compact: true
                            Layout.alignment: Qt.AlignHCenter
                            onClicked: controller.setSearchAllUsers(true)
                        }
                    }
                }
            }
        }
    }

    Item {
        id: participantOverlay
        anchors.fill: parent
        visible: page.detailOpen
        z: 50

        Rectangle {
            anchors.fill: parent
            color: Theme.dark ? "#99000000" : "#66000000"
            MouseArea {
                anchors.fill: parent
                onClicked: page.closeParticipant()
            }
        }

        Rectangle {
            id: participantPanel
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.margins: 12
            width: Math.min(620, parent.width - 24)
            radius: 14
            color: Theme.card
            border.width: 1
            border.color: Theme.borderSoft

            MouseArea {
                anchors.fill: parent
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            text: page.detail.name || "Участник"
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.pixelSize: 20
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: "ID " + (page.detail.id !== undefined ? page.detail.id : "—")
                            color: Theme.muted
                            font.pixelSize: 10
                        }
                    }

                    Rectangle {
                        implicitWidth: projectBadgeText.implicitWidth + 18
                        implicitHeight: 26
                        radius: 13
                        color: page.detail.isProject ? Theme.successBg : Theme.track

                        Text {
                            id: projectBadgeText
                            anchors.centerIn: parent
                            text: page.detail.isProject ? "В проекте" : "Не в проекте"
                            color: page.detail.isProject ? Theme.successText : Theme.muted
                            font.pixelSize: 10
                            font.weight: Font.Medium
                        }
                    }

                    AppButton {
                        text: "×"
                        kind: "ghost"
                        compact: true
                        implicitWidth: 32
                        onClicked: page.closeParticipant()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.borderSoft
                }

                Flickable {
                    id: detailScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: detailColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}

                    ColumnLayout {
                        id: detailColumn
                        width: detailScroll.width
                        spacing: 14

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Text {
                                text: "Контакты"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 12
                                rowSpacing: 5

                                Text {
                                    text: "Телефон"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.phone || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Email"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.email || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Город"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.city || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Theme.borderSoft
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Text {
                                text: "Профиль"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 12
                                rowSpacing: 5

                                Text {
                                    text: "Дата рождения"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.birthday || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Возраст"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.age >= 0 ? page.detail.age + " лет" : "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Пол"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.sex || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Статус"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.status || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Источник"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.advSource || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Способ заведения"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.createSource || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Создан в CRM"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.createdAt || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Обновлён в CRM"
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: page.detail.updatedAt || "—"
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Theme.borderSoft
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true

                                Text {
                                    text: "Проект и теги"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: "Активностей проекта: " + (page.detail.projectActivities || 0)
                                    color: Theme.muted
                                    font.pixelSize: 10
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                Layout.preferredHeight: childrenRect.height
                                spacing: 6

                                Repeater {
                                    model: page.detail.tags || []

                                    Rectangle {
                                        required property var modelData

                                        width: tagLabel.implicitWidth + 16
                                        height: 24
                                        radius: 12
                                        color: modelData.project ? Theme.chip : Theme.track
                                        border.width: 1
                                        border.color: modelData.project ? Theme.accent : Theme.borderSoft

                                        Text {
                                            id: tagLabel
                                            anchors.centerIn: parent
                                            text: modelData.name
                                            textFormat: Text.PlainText
                                            color: modelData.project ? Theme.accent : Theme.muted
                                            font.pixelSize: 10
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: !page.detail.tags || page.detail.tags.length === 0
                                text: "Тегов нет."
                                color: Theme.muted
                                font.pixelSize: 11
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Theme.borderSoft
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true

                                Text {
                                    text: "Заметки"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: page.detail.notesCount || 0
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                            }

                            Text {
                                visible: !page.detail.notes || page.detail.notes.length === 0
                                text: "Заметок пока нет."
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            Rectangle {
                                visible: page.undoVisible
                                Layout.fillWidth: true
                                implicitHeight: 40
                                radius: 8
                                color: Theme.warningBg
                                border.width: 1
                                border.color: Qt.rgba(Theme.warning.r, Theme.warning.g,
                                                      Theme.warning.b, 0.35)

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 8

                                    Text {
                                        text: "Заметка удалена."
                                        color: Theme.warningText
                                        font.pixelSize: 11
                                        Layout.fillWidth: true
                                    }

                                    AppButton {
                                        text: "Отменить"
                                        kind: "secondary"
                                        compact: true
                                        onClicked: page.undoDeleteNote()
                                    }
                                }
                            }

                            Repeater {
                                model: page.detail.notes || []

                                Rectangle {
                                    required property var modelData

                                    Layout.fillWidth: true
                                    implicitHeight: noteLayout.implicitHeight + 20
                                    radius: 10
                                    color: Theme.cardAlt
                                    border.width: 1
                                    border.color: Theme.borderSoft

                                    ColumnLayout {
                                        id: noteLayout
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 5

                                        Text {
                                            text: modelData.body
                                            textFormat: Text.PlainText
                                            color: Theme.text
                                            font.pixelSize: 12
                                            wrapMode: Text.WordWrap
                                            Layout.fillWidth: true
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                text: modelData.author + " · " + modelData.createdLabel
                                                      + (modelData.edited ? " · изменена" : "")
                                                textFormat: Text.PlainText
                                                color: Theme.muted
                                                font.pixelSize: 10
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                            }

                                            PillButton {
                                                text: "Изменить"
                                                onClicked: page.editNote(modelData)
                                            }

                                            PillButton {
                                                text: "Удалить"
                                                onClicked: page.requestDeleteNote(modelData)
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                text: page.editingNoteId >= 0
                                      ? "Редактирование заметки"
                                      : "Новая заметка"
                                color: Theme.muted
                                font.pixelSize: 11
                                Layout.topMargin: 4
                            }

                            TextArea {
                                id: noteInput
                                Layout.fillWidth: true
                                Layout.preferredHeight: 90
                                placeholderText: page.editingNoteId >= 0
                                                 ? "Измените текст заметки…"
                                                 : "Напишите заметку о встрече, звонке или следующем шаге…"
                                color: Theme.text
                                placeholderTextColor: Theme.muted
                                selectionColor: Theme.accentStrong
                                selectedTextColor: Theme.contrastText
                                wrapMode: TextArea.Wrap
                                font.pixelSize: 12
                                leftPadding: 10
                                rightPadding: 10
                                topPadding: 8
                                bottomPadding: 8

                                background: Rectangle {
                                    radius: 8
                                    color: Theme.cardAlt
                                    border.width: noteInput.activeFocus ? 2 : 1
                                    border.color: noteInput.activeFocus ? Theme.accent : Theme.border
                                }

                                Keys.onPressed: function(event) {
                                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                            && (event.modifiers & Qt.ControlModifier)) {
                                        page.addOrUpdateNote();
                                        event.accepted = true;
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                AppButton {
                                    text: page.editingNoteId >= 0 ? "Сохранить" : "Добавить заметку"
                                    compact: true
                                    enabled: noteInput.text.trim().length > 0
                                    onClicked: page.addOrUpdateNote()
                                }

                                AppButton {
                                    visible: page.editingNoteId >= 0
                                    text: "Отмена"
                                    kind: "secondary"
                                    compact: true
                                    onClicked: page.cancelEditNote()
                                }

                                Item {
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: noteInput.text.length + " / 5000"
                                    color: Theme.muted
                                    font.pixelSize: 10
                                }
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 4
                        }
                    }
                }
            }
        }
    }

    Timer {
        id: searchTimer
        interval: 250
        onTriggered: controller.setSearch(searchField.text)
    }

    Timer {
        id: undoTimeout
        interval: 6000
        onTriggered: {
            page.undoVisible = false;
            page.undoNote = null;
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: page.detailOpen && !deleteNoteDialog.opened
        onActivated: page.closeParticipant()
    }

    ConfirmDialog {
        id: deleteNoteDialog
        title: "Удалить заметку?"
        text: "Заметку можно будет восстановить в течение нескольких секунд после удаления."
        confirmText: "Удалить"
        danger: true
        onConfirmed: page.confirmDeleteNote()
    }

    FileDialog {
        id: saveDialog
        title: "Экспорт участников"
        fileMode: FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        currentFile: "participants-" + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".csv"
        onAccepted: controller.exportCsv(selectedFile)
    }
}
