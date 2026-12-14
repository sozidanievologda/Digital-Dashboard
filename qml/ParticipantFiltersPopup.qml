import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: filtersPopup

    property Item page

    parent: Overlay.overlay
    width: 560
    implicitHeight: filtersContent.implicitHeight + 36
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 0
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(Math.max(30, (parent.height - height) / 2)) : 40

    background: Rectangle {
        color: Theme.card
        radius: Theme.radius
        border.width: 1
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        id: filtersContent
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: "Фильтры участников"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            AppButton {
                text: "Закрыть"
                kind: "ghost"
                compact: true
                onClicked: filtersPopup.close()
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 12
            rowSpacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Город"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.cityOptions
                    selectedValue: page.filterDraft.city || "all"
                    onActivated: page.filterDraft.city = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Возраст"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.ageOptions
                    selectedValue: page.filterDraft.age || "all"
                    onActivated: page.filterDraft.age = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Пол"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.sexOptions
                    selectedValue: page.filterDraft.sex || "all"
                    onActivated: page.filterDraft.sex = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Статус клиента"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.statusOptions
                    selectedValue: page.filterDraft.status || "all"
                    onActivated: page.filterDraft.status = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Источник"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.sourceOptions
                    selectedValue: page.filterDraft.source || "all"
                    onActivated: page.filterDraft.source = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Контакты"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.contactOptions
                    selectedValue: page.filterDraft.contacts || "all"
                    onActivated: page.filterDraft.contacts = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Заметки"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.notesOptions
                    selectedValue: page.filterDraft.notes || "all"
                    onActivated: page.filterDraft.notes = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Создан"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.createdOptions
                    selectedValue: page.filterDraft.created || "all"
                    onActivated: page.filterDraft.created = currentValue
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "В работе"; color: Theme.muted; font.pixelSize: 10 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: page.workOptions
                    selectedValue: page.filterDraft.work || "all"
                    onActivated: page.filterDraft.work = currentValue
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8

            AppButton {
                text: "Сбросить"
                kind: "secondary"
                compact: true
                onClicked: page.resetFilters()
            }

            Item {
                Layout.fillWidth: true
            }

            AppButton {
                text: "Применить"
                compact: true
                onClicked: page.applyFilters()
            }
        }
    }

    onOpened: page.filterDraft = controller.participantFilters
}
