import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Card {
    id: root

    property Item page
    property string searchText: ""

    signal tagRequested()

    Layout.fillWidth: true
    Layout.fillHeight: true
    padding: 0

    readonly property real tableWidth: width - 32
    readonly property real columnsWidth: Math.max(0, tableWidth - 36)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            visible: page.selectedCount > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 46
            color: Theme.chip

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 12
                spacing: 8

                Text {
                    text: "Выбрано: " + page.selectedCount
                    color: Theme.text
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                Text {
                    text: page.selectedCount === controller.participantTotal
                          ? "все по текущему фильтру"
                          : "из " + page.formatNumber(controller.participantTotal)
                    color: Theme.muted
                    font.pixelSize: 10
                }

                Item {
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "В работе"
                    kind: "secondary"
                    compact: true
                    onClicked: page.setInWork(true)
                }

                AppButton {
                    text: "Снять"
                    kind: "ghost"
                    compact: true
                    onClicked: page.setInWork(false)
                }

                AppButton {
                    text: "Тег"
                    kind: "secondary"
                    compact: true
                    onClicked: root.tagRequested()
                }

                AppButton {
                    text: "Экспорт"
                    kind: "secondary"
                    compact: true
                    onClicked: page.openSelectionExport()
                }

                AppButton {
                    text: "Сбросить"
                    kind: "ghost"
                    compact: true
                    onClicked: page.clearSelection()
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 42

            Row {
                x: 16
                width: root.tableWidth
                height: parent.height

                Item {
                    width: 36
                    height: parent.height

                    Rectangle {
                        width: 16
                        height: 16
                        anchors.centerIn: parent
                        radius: 4
                        color: page.selectedCount > 0 ? Theme.button : "transparent"
                        border.width: 1
                        border.color: page.selectedCount > 0 ? Theme.button : Theme.border

                        Text {
                            anchors.centerIn: parent
                            text: page.allFilteredSelected ? "✓"
                                  : (page.selectedCount > 0 ? "–" : "")
                            color: Theme.buttonText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }

                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.toggleSelectAll()
                    }
                }

                Repeater {
                    model: page.columns

                    Item {
                        required property int index
                        required property var modelData

                        width: page.columnWidth(modelData.key)
                        height: parent.height
                        clip: true

                        Text {
                            x: 8
                            width: parent.width - 18
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.title
                                  + (controller.sortKey === modelData.key
                                     ? (controller.sortAscending ? " ↑" : " ↓") : "")
                            color: controller.sortKey === modelData.key
                                   ? Theme.accent : Theme.muted
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            horizontalAlignment: modelData.align !== undefined
                                                 ? modelData.align : Text.AlignLeft
                        }

                        HoverHandler {
                            cursorShape: Qt.PointingHandCursor
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.toggleSort(modelData.key)
                        }

                        MouseArea {
                            id: resizeHandle
                            x: parent.width - 4
                            width: 8
                            height: parent.height
                            cursorShape: Qt.SplitHCursor
                            enabled: page.columns.length > 1

                            property string neighborKey: index + 1 < page.columns.length
                                                         ? page.columns[index + 1].key
                                                         : (index > 0 ? page.columns[index - 1].key : "")
                            property real startWeight: 0
                            property real startNeighborWeight: 0
                            property real startTotal: 0
                            property real startX: 0

                            onPressed: function(mouse) {
                                startWeight = page.weightFor(modelData.key);
                                startNeighborWeight = page.weightFor(neighborKey);
                                startTotal = page.totalWeight;
                                startX = mapToItem(root, mouse.x, 0).x;
                            }

                            onPositionChanged: function(mouse) {
                                if (pressed) {
                                    page.resizeColumn(
                                        modelData.key, neighborKey,
                                        startWeight, startNeighborWeight,
                                        startTotal,
                                        mapToItem(root, mouse.x, 0).x - startX);
                                }
                            }

                            onReleased: page.persistColumns()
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
                    required property bool inWork

                    width: participantList.width
                    height: 46

                    Rectangle {
                        anchors.fill: parent
                        color: participantRow.index % 2 === 1
                               ? Theme.cardAlt : "transparent"
                    }

                    Rectangle {
                        anchors.fill: parent
                        visible: !!page.selectedIds[participantId]
                        color: Theme.chip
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

                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.openParticipant(participantRow.participantId)
                    }

                    Row {
                        x: 16
                        width: root.tableWidth
                        height: parent.height

                        Item {
                            width: 36
                            height: parent.height

                            Rectangle {
                                width: 16
                                height: 16
                                anchors.centerIn: parent
                                radius: 4
                                color: page.selectedIds[participantRow.participantId]
                                       ? Theme.button : "transparent"
                                border.width: 1
                                border.color: page.selectedIds[participantRow.participantId]
                                              ? Theme.button : Theme.border

                                Text {
                                    anchors.centerIn: parent
                                    visible: !!page.selectedIds[participantRow.participantId]
                                    text: "✓"
                                    color: Theme.buttonText
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: page.toggleSelection(participantRow.participantId)
                            }
                        }

                        Repeater {
                            model: page.columns

                            Item {
                                required property int index
                                required property var modelData

                                width: page.columnWidth(modelData.key)
                                height: parent.height
                                clip: true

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
                                                ? Text.StyledText : Text.PlainText
                                    color: modelData.key === "name"
                                           ? Theme.text
                                           : modelData.key === "isProject"
                                             ? (participantRow.isProject
                                                ? Theme.successText : Theme.muted)
                                             : modelData.key === "inWork"
                                               ? (participantRow.inWork
                                                  ? Theme.successText : Theme.muted)
                                               : Theme.muted
                                    font.pixelSize: 12
                                    font.weight: modelData.key === "name"
                                                 || (modelData.key === "inWork"
                                                     && participantRow.inWork)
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
                    text: controller.activeFilterCount > 0
                          ? "Текущие фильтры скрыли всех участников. Измените или сбросьте их."
                          : controller.searchAllUsers
                            ? "Попробуйте изменить поисковый запрос"
                            : controller.selectedTagCount === 0
                              ? "Выберите активности на дашборде"
                              : controller.outsideProjectMatches > 0
                                ? "В CRM найдено " + page.formatNumber(controller.outsideProjectMatches)
                                  + " человек с таким ФИО, но они не входят в проект"
                                : root.searchText.length > 0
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
                             && controller.activeFilterCount === 0
                    text: "Показать всю CRM"
                    kind: "secondary"
                    compact: true
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: page.setSearchScope(true)
                }

                AppButton {
                    visible: controller.activeFilterCount > 0
                    text: "Сбросить фильтры"
                    kind: "secondary"
                    compact: true
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: page.resetFilters()
                }
            }
        }

        Rectangle {
            visible: controller.displayedParticipants < controller.participantTotal
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            color: Theme.cardAlt

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8

                Text {
                    text: "Показано " + page.formatNumber(controller.displayedParticipants)
                          + " из " + page.formatNumber(controller.participantTotal)
                    color: Theme.muted
                    font.pixelSize: 10
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Показать ещё"
                    kind: "secondary"
                    compact: true
                    onClicked: controller.showMoreParticipants()
                }
            }
        }
    }
}
