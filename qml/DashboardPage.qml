import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: page
    objectName: "dashboardPage"

    signal navigateSettings()

    property var chartData: ({})
    property var volunteerStats: ({ total: 0, newLast30Days: 0, monthly: [] })
    property string period: "30d"
    property string group: "day"
    property string rangeStart: ""
    property string rangeEnd: ""
    property string chartError: ""
    property string calendarTarget: ""
    property int calendarMonth: new Date().getMonth()
    property int calendarYear: new Date().getFullYear()
    property int pendingRemoveTagId: 0
    property string pendingRemoveTagName: ""
    property var selectedTagValue: ""
    property var availableTagOptions: [{ value: "", label: "Выберите тег из CRM" }]

    readonly property var monthNames: [
        "январь", "февраль", "март", "апрель", "май", "июнь",
        "июль", "август", "сентябрь", "октябрь", "ноябрь", "декабрь"
    ]
    readonly property var dailyPeriods: [
        { key: "7d", label: "7д" },
        { key: "30d", label: "30д" },
        { key: "90d", label: "90д" },
        { key: "quarter", label: "Квартал" },
        { key: "12m", label: "12м" },
        { key: "all", label: "всё" }
    ]
    readonly property var monthlyPeriods: [
        { key: "1m", label: "1м" },
        { key: "3m", label: "3м" },
        { key: "6m", label: "6м" },
        { key: "12m", label: "12м" },
        { key: "all", label: "всё" }
    ]

    function formatNumber(value) {
        const number = Math.round(Number(value));
        return number.toString().replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    }

    function openHistoryExport() {
        if (chartData && chartData.pensioners && chartData.pensioners.length > 0)
            historySaveDialog.open();
    }

    function requestRemoveTag(tagId, tagName) {
        page.pendingRemoveTagId = tagId;
        page.pendingRemoveTagName = tagName;
        tagRemoveDialog.open();
    }

    function confirmRemoveTag() {
        if (page.pendingRemoveTagId <= 0)
            return;
        controller.removeTag(page.pendingRemoveTagId);
        page.pendingRemoveTagId = 0;
        page.pendingRemoveTagName = "";
    }

    function reloadChart() {
        chartData = controller.history(period, group, rangeStart, rangeEnd);
        chartError = chartData.error || "";
    }

    function setGroup(newGroup) {
        if (group === newGroup)
            return;

        const periods = newGroup === "month" ? monthlyPeriods : dailyPeriods;
        let valid = false;
        for (let index = 0; index < periods.length; ++index) {
            if (periods[index].key === period) {
                valid = true;
                break;
            }
        }

        group = newGroup;
        if (!valid && period !== "custom")
            period = newGroup === "month" ? "3m" : "30d";
    }

    function selectPeriod(key) {
        if (period === key && rangeStart.length === 0 && rangeEnd.length === 0)
            return;

        rangeStart = "";
        rangeEnd = "";
        chartError = "";
        if (period === key)
            reloadChart();
        else
            period = key;
    }

    function applyRange() {
        if (rangeStart.length === 0 || rangeEnd.length === 0) {
            chartError = "Выберите обе даты интервала.";
            return;
        }
        if (rangeStart > rangeEnd) {
            chartError = "Дата начала не может быть позже даты окончания.";
            return;
        }

        chartError = "";
        if (period === "custom")
            reloadChart();
        else
            period = "custom";
    }

    function openCalendar(target) {
        calendarTarget = target;
        const iso = target === "start" ? rangeStart : rangeEnd;
        let date = iso.length > 0 ? new Date(iso + "T00:00:00") : new Date();
        if (isNaN(date.getTime()))
            date = new Date();
        calendarMonth = date.getMonth();
        calendarYear = date.getFullYear();
        calendarPopup.open();
    }

    function pickDate(value) {
        const date = value instanceof Date ? value : new Date(value);
        if (isNaN(date.getTime()))
            return;

        const iso = date.getFullYear() + "-" + pad2(date.getMonth() + 1)
            + "-" + pad2(date.getDate());
        if (calendarTarget === "start")
            rangeStart = iso;
        else
            rangeEnd = iso;
        chartError = "";
        calendarPopup.close();
    }

    function shiftCalendarMonth(delta) {
        const date = new Date(calendarYear, calendarMonth + delta, 1);
        calendarMonth = date.getMonth();
        calendarYear = date.getFullYear();
    }

    function calendarLabel() {
        return monthNames[calendarMonth] + " " + calendarYear;
    }

    function pad2(value) {
        return value < 10 ? "0" + value : String(value);
    }

    function formatDisplayDate(value) {
        if (!value)
            return "";
        const parts = value.split("-");
        return parts.length === 3 ? parts[2] + "." + parts[1] + "." + parts[0] : value;
    }

    function dayIso(model) {
        return model.year + "-" + pad2(model.month + 1) + "-" + pad2(model.day);
    }

    function isSelectedDay(model) {
        const selected = calendarTarget === "start" ? rangeStart : rangeEnd;
        return selected.length > 0 && dayIso(model) === selected;
    }

    function chartNote() {
        if (!chartData)
            return "";
        if (chartData.source === "tags") {
            return group === "month"
                ? "Столбцы показывают новых участников по выбранным тегам. История рассчитана по датам создания карточек в CRM и является оценкой."
                : "История по выбранным тегам рассчитана по датам создания карточек в CRM и является оценкой.";
        }
        if (chartData.approximate) {
            return group === "month"
                ? "Столбцы показывают новых участников за месяц. История до первого сбора данных рассчитана по датам создания карточек и является оценкой."
                : "Часть истории до первого сбора данных рассчитана по датам создания карточек в CRM и является оценкой.";
        }
        return "";
    }

    function addTag() {
        const value = page.selectedTagValue;
        if (value === undefined || value === null || value === "")
            return;
        if (controller.addTag(tagSelector.currentText))
            page.selectedTagValue = "";
    }

    function refreshAvailableTags() {
        const tags = controller.crmTags() || [];
        const options = [];
        for (let i = 0; i < tags.length; ++i) {
            if (!tags[i].project)
                options.push({ value: tags[i].id, label: tags[i].name });
        }
        page.availableTagOptions = options.length > 0
                ? [{ value: "", label: "Выберите тег из CRM" }].concat(options)
                : [{ value: "", label: "Нет доступных тегов CRM" }];
        if (options.length === 0)
            page.selectedTagValue = "";
    }

    function refreshVolunteerStats() {
        page.volunteerStats = controller.volunteerStats();
    }

    Component.onCompleted: {
        reloadChart();
        refreshAvailableTags();
        refreshVolunteerStats();
    }
    onPeriodChanged: reloadChart()
    onGroupChanged: reloadChart()

    onVisibleChanged: {
        if (visible)
            refreshVolunteerStats();
    }

    Connections {
        target: controller
        function onDataRevisionChanged() {
            page.reloadChart();
            page.refreshAvailableTags();
            page.refreshVolunteerStats();
        }
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.implicitHeight + 56
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: content
            x: 28
            y: 24
            width: parent.width - 56
            spacing: 18

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "Дашборд"
                        color: Theme.text
                        font.pixelSize: 26
                        font.weight: Font.Bold
                    }

                    Text {
                        text: "Участники проекта «Цифровой наставник» и динамика вовлечения"
                        color: Theme.muted
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                StatusChip {
                    status: controller.dataStatus
                    Layout.alignment: Qt.AlignVCenter
                }

                AppButton {
                    text: controller.syncing ? "Обновление…" : "Обновить"
                    enabled: !controller.syncing && controller.apiKeyConfigured
                    onClicked: controller.syncNow(false)
                    Layout.alignment: Qt.AlignVCenter
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: controller.syncing

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 4
                    radius: 2
                    color: Theme.track

                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(100, controller.syncProgress)) / 100
                        height: parent.height
                        radius: 2
                        color: Theme.accent
                    }
                }

                Text {
                    text: controller.syncMessage
                    color: Theme.muted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: noKeyRow.implicitHeight + 24
                radius: 10
                color: Theme.warningBg
                border.width: 1
                border.color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.35)
                visible: !controller.apiKeyConfigured

                RowLayout {
                    id: noKeyRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    Text {
                        text: "Укажите API-ключ CRM «МойКласс» в настройках, чтобы загрузить данные проекта."
                        color: Theme.warningText
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    AppButton {
                        text: "Открыть настройки"
                        kind: "secondary"
                        compact: true
                        onClicked: page.navigateSettings()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: emptyRow.implicitHeight + 24
                radius: 10
                color: Theme.warningBg
                border.width: 1
                border.color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.35)
                visible: controller.apiKeyConfigured
                         && (controller.dataStatus === "empty" || controller.dataStatus === "error")

                RowLayout {
                    id: emptyRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    Text {
                        text: controller.dataStatus === "error"
                              ? "Не удалось загрузить данные. Проверьте настройки подключения и повторите синхронизацию."
                              : "Данных пока нет. Загрузите участников из CRM, чтобы построить дашборд."
                        color: Theme.warningText
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    AppButton {
                        text: "Синхронизировать"
                        kind: "secondary"
                        compact: true
                        enabled: !controller.syncing
                        onClicked: controller.syncNow(false)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 18

                StatCard {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    title: "Участники проекта"
                    value: page.formatNumber(controller.projectUsers)
                    hint: "по выбранным активностям"
                    accent: Theme.accent
                }

                VolunteerStatCard {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    total: page.volunteerStats.total || 0
                    allTotal: page.volunteerStats.allTotal || 0
                    newLast30Days: page.volunteerStats.newLast30Days || 0
                    monthly: page.volunteerStats.monthly || []
                }

                StatCard {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    title: "Всего в CRM"
                    value: page.formatNumber(controller.totalUsers)
                    hint: "пользователей"
                    accent: Theme.warning
                }

                StatCard {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    title: "Активности"
                    value: controller.selectedTagCount + " / " + controller.totalTagCount
                    hint: "выбрано тегов"
                    accent: Theme.accentStrong
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 500
                spacing: 18

                Card {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    padding: 20

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Text {
                                text: "Динамика вовлечения"
                                color: Theme.text
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Text {
                                text: "обновлено " + controller.lastUpdated
                                color: Theme.muted
                                font.pixelSize: 10
                            }

                            AppButton {
                                text: "Экспорт CSV"
                                kind: "secondary"
                                compact: true
                                enabled: page.chartData.pensioners !== undefined
                                         && page.chartData.pensioners.length > 0
                                onClicked: historySaveDialog.open()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            PillButton {
                                text: "Накопительно"
                                active: page.group === "day"
                                onClicked: page.setGroup("day")
                            }

                            PillButton {
                                text: "По месяцам"
                                active: page.group === "month"
                                onClicked: page.setGroup("month")
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 8
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: page.group === "month" ? page.monthlyPeriods
                                                              : page.dailyPeriods

                                PillButton {
                                    required property var modelData

                                    text: modelData.label
                                    active: page.period === modelData.key
                                    onClicked: page.selectPeriod(modelData.key)
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 8
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                text: "с"
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            DateField {
                                id: rangeStartField
                                text: page.formatDisplayDate(page.rangeStart)
                                onClicked: page.openCalendar("start")
                            }

                            Text {
                                text: "по"
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            DateField {
                                id: rangeEndField
                                text: page.formatDisplayDate(page.rangeEnd)
                                onClicked: page.openCalendar("end")
                            }

                            AppButton {
                                text: "Применить"
                                compact: true
                                onClicked: page.applyRange()
                            }

                            Item {
                                Layout.fillWidth: true
                            }
                        }

                        Text {
                            text: page.chartError
                            visible: text.length > 0
                            color: Theme.dangerText
                            font.pixelSize: 10
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            StackLayout {
                                anchors.fill: parent
                                currentIndex: page.group === "month" ? 1 : 0

                                LineChart {
                                    points: page.chartData.pensioners || []
                                }

                                BarChart {
                                    points: page.chartData.pensioners || []
                                }
                            }
                        }

                        Text {
                            text: page.chartNote()
                            visible: text.length > 0
                            color: Theme.warningText
                            font.pixelSize: 10
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Card {
                    Layout.preferredWidth: 340
                    Layout.fillHeight: true
                    padding: 18

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                text: "Активности проекта"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }

                            Text {
                                text: controller.selectedTagCount + " / " + controller.totalTagCount
                                color: Theme.muted
                                font.pixelSize: 11
                            }

                            PillButton {
                                text: controller.allTagsSelected ? "Снять" : "Все"
                                active: controller.allTagsSelected
                                onClicked: controller.setAllTagsSelected(!controller.allTagsSelected)
                            }
                        }

                        ListView {
                            id: tagList
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 1
                            model: controller.tags
                            ScrollBar.vertical: ScrollBar {}

                            delegate: Item {
                                id: tagRow

                                required property int tagId
                                required property string name
                                required property int users
                                required property bool custom
                                required property bool selected

                                width: tagList.width
                                height: 34

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 6
                                    color: tagHover.hovered ? Theme.track : "transparent"
                                }

                                Rectangle {
                                    x: 0
                                    width: 18
                                    height: 18
                                    radius: 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: tagRow.selected ? Theme.accentStrong : "transparent"
                                    border.width: 1
                                    border.color: tagRow.selected ? Theme.accentStrong : Theme.border

                                    Text {
                                        anchors.centerIn: parent
                                        text: "✓"
                                        color: Theme.contrastText
                                        font.pixelSize: 12
                                        font.weight: Font.Bold
                                        visible: tagRow.selected
                                    }
                                }

                                Text {
                                    x: 28
                                    width: parent.width - 28 - 52 - (tagRow.custom ? 20 : 0)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: tagRow.name
                                    textFormat: Text.PlainText
                                    color: Theme.text
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }

                                Text {
                                    x: parent.width - 46 - (tagRow.custom ? 20 : 0)
                                    width: 40
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: tagRow.users
                                    color: Theme.muted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignRight
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton
                                    onClicked: controller.setTagSelected(tagRow.tagId, !tagRow.selected)
                                }

                                Item {
                                    visible: tagRow.custom
                                    x: parent.width - 20
                                    width: 18
                                    height: 18
                                    anchors.verticalCenter: parent.verticalCenter

                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        color: removeHover.hovered ? Theme.danger : Theme.muted
                                        font.pixelSize: 15
                                    }

                                    HoverHandler {
                                        id: removeHover
                                        cursorShape: Qt.PointingHandCursor
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: page.requestRemoveTag(tagRow.tagId, tagRow.name)
                                    }
                                }

                                HoverHandler {
                                    id: tagHover
                                    cursorShape: Qt.PointingHandCursor
                                }
                            }
                        }

                        Text {
                            visible: controller.totalTagCount === 0
                            text: "Активности появятся после первой синхронизации с CRM."
                            color: Theme.muted
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            AppComboBox {
                                id: tagSelector
                                Layout.fillWidth: true
                                model: page.availableTagOptions
                                selectedValue: page.selectedTagValue
                                onActivated: page.selectedTagValue = currentValue
                            }

                            AppButton {
                                text: "Добавить"
                                compact: true
                                enabled: page.selectedTagValue !== undefined
                                         && page.selectedTagValue !== null
                                         && String(page.selectedTagValue).length > 0
                                onClicked: page.addTag()
                            }
                        }

                        Text {
                            text: "Тег должен уже существовать в CRM и быть загруженным."
                            color: Theme.muted
                            font.pixelSize: 10
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 8
            }
        }

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }
    }

    Popup {
        id: calendarPopup
        parent: Overlay.overlay
        width: 320
        height: implicitHeight
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round((parent.height - height) / 2) : 0
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 14

        background: Rectangle {
            color: Theme.card
            radius: 14
            border.width: 1
            border.color: Theme.borderSoft
        }

        contentItem: ColumnLayout {
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                PillButton {
                    text: "←"
                    onClicked: page.shiftCalendarMonth(-1)
                }

                Text {
                    text: page.calendarLabel()
                    color: Theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }

                PillButton {
                    text: "→"
                    onClicked: page.shiftCalendarMonth(1)
                }
            }

            Row {
                Layout.alignment: Qt.AlignHCenter
                spacing: 2

                Repeater {
                    model: ["пн", "вт", "ср", "чт", "пт", "сб", "вс"]

                    Text {
                        width: 34
                        text: modelData
                        color: Theme.muted
                        font.pixelSize: 10
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }

            MonthGrid {
                id: monthGrid
                Layout.alignment: Qt.AlignHCenter
                month: page.calendarMonth
                year: page.calendarYear
                spacing: 2
                onClicked: function(date) { page.pickDate(date) }

                delegate: Item {
                    required property var model

                    implicitWidth: 34
                    implicitHeight: 30

                    Rectangle {
                        anchors.fill: parent
                        radius: 7
                        color: page.isSelectedDay(model) ? Theme.chip : "transparent"
                        border.width: page.isSelectedDay(model) ? 1 : 0
                        border.color: Theme.accent
                    }

                    Text {
                        anchors.centerIn: parent
                        text: model.day
                        color: model.month === page.calendarMonth ? Theme.text : Theme.muted
                        opacity: model.month === page.calendarMonth ? 1 : 0.25
                        font.pixelSize: 12
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: page.calendarTarget === "start" ? "Дата начала" : "Дата окончания"
                    color: Theme.muted
                    font.pixelSize: 10
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Отмена"
                    kind: "secondary"
                    compact: true
                    onClicked: calendarPopup.close()
                }
            }
        }
    }

    ConfirmDialog {
        id: tagRemoveDialog
        title: "Убрать активность из проекта?"
        text: "«" + page.pendingRemoveTagName + "» перестанет учитываться в проекте. "
              + "Пользователи и данные CRM останутся без изменений."
        confirmText: "Убрать"
        danger: true
        onConfirmed: page.confirmRemoveTag()
    }

    FileDialog {
        id: historySaveDialog
        title: "Экспорт истории"
        fileMode: FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        currentFile: "digital-mentor-"
                     + (page.group === "month" ? "monthly-" : "")
                     + (page.chartData.start || "") + "_"
                     + (page.chartData.end || "") + ".csv"
        onAccepted: controller.exportHistoryCsv(selectedFile, page.chartData)
    }
}
