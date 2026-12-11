import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: participantOverlay

    property Item page
    property string noteText: ""
    property string crmCommentText: ""

    onNoteTextChanged: {
        if (noteInput.text !== noteText)
            noteInput.text = noteText;
    }
    onCrmCommentTextChanged: {
        if (crmCommentInput.text !== crmCommentText)
            crmCommentInput.text = crmCommentText;
    }

    function focusNote() { noteInput.forceActiveFocus(); }
    function focusComment() { crmCommentInput.forceActiveFocus(); }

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

                Rectangle {
                    visible: page.detail.inWork === true
                    implicitWidth: workBadgeText.implicitWidth + 18
                    implicitHeight: 26
                    radius: 13
                    color: Theme.chip

                    Text {
                        id: workBadgeText
                        anchors.centerIn: parent
                        text: "В работе"
                        color: Theme.accent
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

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                AppButton {
                    text: "Изменить"
                    kind: "secondary"
                    compact: true
                    enabled: controller.apiKeyConfigured
                         && !controller.participantMutationBusy
                    onClicked: page.openParticipantEditor()
                }

                AppButton {
                    text: page.detail.inWork ? "Снять «в работе»" : "В работу"
                    kind: "secondary"
                    compact: true
                    onClicked: page.toggleDetailWork()
                }

                AppButton {
                    text: "Удалить"
                    kind: "danger"
                    compact: true
                    enabled: controller.apiKeyConfigured
                         && !controller.participantMutationBusy
                    onClicked: page.requestDeleteParticipant()
                }

                Item {
                    Layout.fillWidth: true
                }

                Text {
                    visible: !controller.apiKeyConfigured
                    text: "Для изменения нужен API-ключ"
                    color: Theme.muted
                    font.pixelSize: 10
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

                    ColumnLayout {
                        visible: (page.detail.attributes || []).length > 0
                        Layout.fillWidth: true
                        spacing: 5

                        Text {
                            text: "Дополнительные поля"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Repeater {
                            model: page.detail.attributes || []

                            RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 10

                                Text {
                                    text: modelData.name
                                    textFormat: Text.PlainText
                                    color: Theme.muted
                                    font.pixelSize: 11
                                    Layout.preferredWidth: 145
                                    elide: Text.ElideRight
                                }

                                Text {
                                    text: modelData.value
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        visible: (page.detail.filials || []).length > 0
                        Layout.fillWidth: true
                        spacing: 5

                        Text {
                            text: "Филиалы"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Flow {
                            Layout.fillWidth: true
                            Layout.preferredHeight: childrenRect.height
                            spacing: 6

                            Repeater {
                                model: page.detail.filials || []

                                Rectangle {
                                    required property var modelData
                                    width: filialLabel.implicitWidth + 16
                                    height: 24
                                    radius: 12
                                    color: Theme.track
                                    border.width: 1
                                    border.color: Theme.borderSoft

                                    Text {
                                        id: filialLabel
                                        anchors.centerIn: parent
                                        text: modelData.name
                                        textFormat: Text.PlainText
                                        color: Theme.muted
                                        font.pixelSize: 10
                                    }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        visible: (page.detail.links || []).length > 0
                        Layout.fillWidth: true
                        spacing: 5

                        Text {
                            text: "Связи"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Repeater {
                            model: page.detail.links || []

                            RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 10

                                Text {
                                    text: modelData.label
                                    textFormat: Text.PlainText
                                    color: Theme.muted
                                    font.pixelSize: 11
                                    Layout.preferredWidth: 90
                                }

                                Text {
                                    text: modelData.value
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: (page.detail.attributes || []).length > 0
                                 || (page.detail.filials || []).length > 0
                                 || (page.detail.links || []).length > 0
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

                            AppButton {
                                text: "Изменить"
                                kind: "secondary"
                                compact: true
                                enabled: controller.apiKeyConfigured
                                     && !controller.participantMutationBusy
                                onClicked: page.openCrmTags()
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            Layout.preferredHeight: childrenRect.height
                            spacing: 6

                            Repeater {
                                model: page.detail.tags || []

                                Rectangle {
                                    id: tagChip
                                    required property var modelData

                                    readonly property bool removable: !modelData.local
                                                                      && modelData.id > 0
                                    width: tagLabel.implicitWidth + 16
                                           + (removable ? 18 : 0)
                                    height: 24
                                    radius: 12
                                    color: modelData.project ? Theme.chip : Theme.track
                                    border.width: 1
                                    border.color: modelData.project ? Theme.accent : Theme.borderSoft

                                    RowLayout {
                                        anchors.centerIn: parent
                                        spacing: 4

                                        Text {
                                            id: tagLabel
                                            text: modelData.name
                                            textFormat: Text.PlainText
                                            color: modelData.project ? Theme.accent : Theme.muted
                                            font.pixelSize: 10
                                        }

                                        Text {
                                            visible: tagChip.removable
                                            text: "×"
                                            color: removeCrmTagHover.hovered
                                                   ? Theme.danger : Theme.muted
                                            font.pixelSize: 13

                                            HoverHandler {
                                                id: removeCrmTagHover
                                                cursorShape: Qt.PointingHandCursor
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                enabled: !controller.participantMutationBusy
                                                onClicked: page.removeCrmTag(modelData.id)
                                            }
                                        }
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
                                text: "Заметки (локально)"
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
                            onTextChanged: {
                                if (noteText !== text)
                                    noteText = text;
                            }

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
                                text: "Комментарии CRM"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Text {
                                text: page.crmComments.length
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            AppButton {
                                text: "Обновить"
                                kind: "ghost"
                                compact: true
                                enabled: !page.crmCommentsLoading
                                onClicked: page.reloadCrmComments()
                            }
                        }

                        Text {
                            text: "Видны сотрудникам в CRM «Мой Класс»."
                            color: Theme.muted
                            font.pixelSize: 10
                            Layout.fillWidth: true
                        }

                        Text {
                            visible: page.crmCommentsLoading
                            text: "Загрузка комментариев…"
                            color: Theme.muted
                            font.pixelSize: 11
                        }

                        Text {
                            visible: !page.crmCommentsLoading
                                     && page.crmCommentsError.length > 0
                            text: page.crmCommentsError
                            textFormat: Text.PlainText
                            color: Theme.dangerText
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Text {
                            visible: !page.crmCommentsLoading
                                     && page.crmCommentsError.length === 0
                                     && page.crmComments.length === 0
                            text: "Комментариев CRM пока нет."
                            color: Theme.muted
                            font.pixelSize: 11
                        }

                        Repeater {
                            model: page.crmComments

                            Rectangle {
                                required property var modelData

                                Layout.fillWidth: true
                                implicitHeight: crmCommentLayout.implicitHeight + 20
                                radius: 10
                                color: Theme.cardAlt
                                border.width: 1
                                border.color: Theme.borderSoft

                                ColumnLayout {
                                    id: crmCommentLayout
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
                                            text: modelData.author + " · "
                                                  + modelData.createdLabel
                                                  + (modelData.edited ? " · изменён" : "")
                                            textFormat: Text.PlainText
                                            color: Theme.muted
                                            font.pixelSize: 10
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            visible: modelData.showToUser === true
                                            text: "виден ученику"
                                            color: Theme.accent
                                            font.pixelSize: 9
                                        }

                                        PillButton {
                                            text: "Изменить"
                                            enabled: !controller.commentMutationBusy
                                            onClicked: page.editCrmComment(modelData)
                                        }

                                        PillButton {
                                            text: "Удалить"
                                            enabled: !controller.commentMutationBusy
                                            onClicked: page.requestDeleteCrmComment(modelData)
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            text: page.editingCrmCommentId >= 0
                                  ? "Редактирование комментария CRM"
                                  : "Новый комментарий CRM"
                            color: Theme.muted
                            font.pixelSize: 11
                            Layout.topMargin: 4
                        }

                        TextArea {
                            id: crmCommentInput
                            Layout.fillWidth: true
                            Layout.preferredHeight: 84
                            placeholderText: page.editingCrmCommentId >= 0
                                             ? "Измените комментарий…"
                                             : "Напишите комментарий для сотрудников CRM…"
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
                            enabled: !controller.commentMutationBusy
                            onTextChanged: {
                                if (crmCommentText !== text)
                                    crmCommentText = text;
                            }

                            background: Rectangle {
                                radius: 8
                                color: Theme.cardAlt
                                border.width: crmCommentInput.activeFocus ? 2 : 1
                                border.color: crmCommentInput.activeFocus
                                              ? Theme.accent : Theme.border
                            }

                            Keys.onPressed: function(event) {
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                        && (event.modifiers & Qt.ControlModifier)) {
                                    page.addOrUpdateCrmComment();
                                    event.accepted = true;
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                implicitWidth: 16
                                implicitHeight: 16
                                radius: 4
                                color: page.crmCommentShowToUser
                                       ? Theme.button : "transparent"
                                border.width: 1
                                border.color: page.crmCommentShowToUser
                                              ? Theme.button : Theme.border

                                Text {
                                    anchors.centerIn: parent
                                    visible: page.crmCommentShowToUser
                                    text: "✓"
                                    color: Theme.buttonText
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: page.crmCommentShowToUser = !page.crmCommentShowToUser
                                }
                            }

                            Text {
                                text: "Виден ученику"
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            Item {
                                Layout.fillWidth: true
                            }

                            AppButton {
                                text: page.editingCrmCommentId >= 0
                                      ? "Сохранить" : "Добавить комментарий"
                                compact: true
                                enabled: !controller.commentMutationBusy
                                         && crmCommentInput.text.trim().length > 0
                                onClicked: page.addOrUpdateCrmComment()
                            }

                            AppButton {
                                visible: page.editingCrmCommentId >= 0
                                text: "Отмена"
                                kind: "secondary"
                                compact: true
                                enabled: !controller.commentMutationBusy
                                onClicked: page.cancelCrmCommentEdit()
                            }

                            Text {
                                text: crmCommentInput.text.length + " / 1000"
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
