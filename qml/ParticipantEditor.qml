import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: root

    property bool editing: false
    property int userId: 0
    property bool busy: false
    property string errorText: ""
    property var statusOptions: []
    property var sourceOptions: []
    property string sexValue: "0"
    property int statusValue: -1
    property int sourceValue: -1

    signal saveRequested(var data)
    signal cancelRequested()

    parent: Overlay.overlay
    width: 500
    implicitHeight: editorContent.implicitHeight + 36
    modal: true
    focus: true
    closePolicy: root.busy
                 ? Popup.NoAutoClose
                 : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
    padding: 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(Math.max(20, (parent.height - height) / 2)) : 30

    readonly property var sexOptions: {
        const options = [
            { value: "1", label: "Мужской" },
            { value: "2", label: "Женский" }
        ];
        if (!editing || sexValue === "0")
            options.unshift({ value: "0", label: "Не указан" });
        return options;
    }

    function openCreate() {
        editing = false;
        userId = 0;
        busy = false;
        errorText = "";
        nameField.text = "";
        phoneField.text = "";
        emailField.text = "";
        cityField.text = "";
        birthdayField.text = "";
        sexValue = "0";
        statusValue = -1;
        sourceValue = -1;
        statusOptions = [{ value: -1, label: "Не указан" }]
                        .concat(controller.referenceOptions("status"));
        sourceOptions = [{ value: -1, label: "Не указан" }]
                        .concat(controller.referenceOptions("source"));
        open();
        Qt.callLater(function() { nameField.forceActiveFocus(); });
    }

    function openEdit(detail) {
        editing = true;
        userId = detail.id || 0;
        busy = false;
        errorText = "";
        nameField.text = detail.name || "";
        phoneField.text = detail.phone || "";
        emailField.text = detail.email || "";
        cityField.text = detail.city && detail.city !== "Не указан" ? detail.city : "";
        birthdayField.text = detail.birthday || "";
        sexValue = detail.sexId === "1" || detail.sexId === "2" ? detail.sexId : "0";
        statusValue = detail.clientStateId !== undefined ? detail.clientStateId : -1;
        sourceValue = detail.advSourceId !== undefined ? detail.advSourceId : -1;
        statusOptions = [{ value: -1, label: "Не изменять" }]
                        .concat(controller.referenceOptions("status"));
        sourceOptions = [{ value: -1, label: "Не изменять" }]
                        .concat(controller.referenceOptions("source"));
        open();
        Qt.callLater(function() { nameField.forceActiveFocus(); });
    }

    function showError(message) {
        busy = false;
        errorText = message || "Не удалось сохранить изменения.";
    }

    function cancel() {
        if (busy)
            return;
        cancelRequested();
        close();
    }

    function submit() {
        if (busy)
            return;

        const name = nameField.text.trim();
        if (name.length === 0) {
            errorText = "Укажите ФИО участника.";
            return;
        }

        const birthday = birthdayField.text.trim();
        if (birthday.length > 0 && !/^\d{4}-\d{2}-\d{2}$/.test(birthday)) {
            errorText = "Дата рождения должна быть в формате ГГГГ-ММ-ДД.";
            return;
        }

        errorText = "";
        saveRequested({
            id: root.userId,
            name: name,
            phone: phoneField.text.trim(),
            email: emailField.text.trim(),
            city: cityField.text.trim(),
            birthday: birthday,
            sex: root.sexValue,
            clientStateId: root.statusValue,
            advSourceId: root.sourceValue
        });
    }

    background: Rectangle {
        color: Theme.card
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        id: editorContent
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        RowLayout {
            Layout.fillWidth: true

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    text: root.editing ? "Редактирование участника" : "Новый участник"
                    color: Theme.text
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                Text {
                    visible: root.editing
                    text: "Изменения сохраняются в CRM «Мой Класс»."
                    color: Theme.muted
                    font.pixelSize: 10
                }
            }

            AppButton {
                text: "Закрыть"
                kind: "ghost"
                compact: true
                enabled: !root.busy
                onClicked: root.cancel()
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 12
            rowSpacing: 8

            ColumnLayout {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                spacing: 4
                Text { text: "ФИО *"; color: Theme.muted; font.pixelSize: 10 }
                AppTextField {
                    id: nameField
                    Layout.fillWidth: true
                    enabled: !root.busy
                    placeholderText: "Фамилия Имя Отчество"
                    onAccepted: root.submit()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Телефон"; color: Theme.muted; font.pixelSize: 10 }
                AppTextField {
                    id: phoneField
                    Layout.fillWidth: true
                    enabled: !root.busy
                    placeholderText: "+7 900 000-00-00"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Email"; color: Theme.muted; font.pixelSize: 10 }
                AppTextField {
                    id: emailField
                    Layout.fillWidth: true
                    enabled: !root.busy
                    placeholderText: "name@example.com"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Город"; color: Theme.muted; font.pixelSize: 10 }
                AppTextField {
                    id: cityField
                    Layout.fillWidth: true
                    enabled: !root.busy
                    placeholderText: "Вологда"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Дата рождения"; color: Theme.muted; font.pixelSize: 10 }
                AppTextField {
                    id: birthdayField
                    Layout.fillWidth: true
                    enabled: !root.busy
                    placeholderText: "ГГГГ-ММ-ДД"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Пол"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    enabled: !root.busy
                    model: root.sexOptions
                    selectedValue: root.sexValue
                    onActivated: root.sexValue = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Статус клиента"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    enabled: !root.busy
                    model: root.statusOptions
                    selectedValue: root.statusValue
                    onActivated: root.statusValue = Number(currentValue)
                }
            }

            ColumnLayout {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Источник"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    enabled: !root.busy
                    model: root.sourceOptions
                    selectedValue: root.sourceValue
                    onActivated: root.sourceValue = Number(currentValue)
                }
            }
        }

        Text {
            visible: root.errorText.length > 0
            text: root.errorText
            textFormat: Text.PlainText
            color: Theme.dangerText
            font.pixelSize: 11
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Rectangle {
            visible: root.busy
            Layout.fillWidth: true
            implicitHeight: 34
            radius: 8
            color: Theme.chip

            Text {
                anchors.centerIn: parent
                text: "Сохраняем изменения в CRM…"
                color: Theme.accent
                font.pixelSize: 11
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            spacing: 8

            Item {
                Layout.fillWidth: true
            }

            AppButton {
                text: "Отмена"
                kind: "secondary"
                compact: true
                enabled: !root.busy
                onClicked: root.cancel()
            }

            AppButton {
                text: root.editing ? "Сохранить" : "Добавить"
                compact: true
                enabled: !root.busy && nameField.text.trim().length > 0
                onClicked: root.submit()
            }
        }
    }

    onClosed: {
        root.busy = false;
        root.errorText = "";
    }
}
