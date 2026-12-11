import QtCore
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
    property var selectedIds: ({})
    property var crmTagSelection: ({})
    property var crmComments: []
    property bool crmCommentsLoading: false
    property string crmCommentsError: ""
    property int editingCrmCommentId: -1
    property int pendingDeleteCrmCommentId: 0
    property bool crmCommentShowToUser: true
    property var filterOptions: ({ cities: [], statuses: [], sources: [] })
    property var filterDraft: ({})
    property var savedViews: []
    property var hiddenColumns: ({})
    property var columnWeights: ({})
    property var pendingSelectionIds: []
    property int pendingDeleteParticipantId: 0
    property bool suppressSearch: false
    property bool uiReady: false

    readonly property int selectedCount: Object.keys(selectedIds).length
    readonly property bool allFilteredSelected: selectedCount > 0
                                                 && selectedCount === controller.participantTotal

    Settings {
        id: tableSettings
        category: "participantsTable"
        property string hiddenColumnsJson: "[]"
        property string columnWeightsJson: "{}"
        property string savedViewsJson: "[]"
    }

    Component.onCompleted: loadUiState()

    onVisibleChanged: {
        if (!visible && detailOpen)
            closeParticipant();
        if (visible)
            refreshFilterOptions();
    }

    Connections {
        target: controller

        function onDataRevisionChanged() {
            page.refreshFilterOptions();
        }

        function onSearchScopeChanged() {
            page.refreshFilterOptions();
        }

        function onParticipantMutationFinished(ok, message, userId, operation) {
            if (operation === "delete") {
                page.pendingDeleteParticipantId = 0;
                if (ok) {
                    if (page.detailUserId === userId)
                        page.closeParticipant();
                    page.clearSelection();
                }
                return;
            }

            if (participantEditor.opened) {
                if (ok)
                    participantEditor.close();
                else
                    participantEditor.showError(message);
            }
            if (!ok)
                return;

            if (operation === "create") {
                page.clearSelection();
                page.suppressSearch = true;
                searchField.text = "";
                page.suppressSearch = false;
                searchTimer.stop();
                controller.setSearch("");
                controller.setSearchAllUsers(true);
                controller.setParticipantFilters(page.defaultFilters());
                Qt.callLater(function() { page.openParticipant(userId); });
            } else if (page.detailUserId === userId) {
                page.refreshDetail();
            }
        }

        function onParticipantCommentsLoaded(userId, comments, error) {
            if (userId !== page.detailUserId)
                return;
            page.crmComments = comments;
            page.crmCommentsLoading = false;
            page.crmCommentsError = error || "";
        }

        function onParticipantCommentMutationFinished(ok, message, userId) {
            if (userId !== page.detailUserId)
                return;
            if (ok) {
                page.editingCrmCommentId = -1;
                page.crmCommentInput.text = "";
                page.crmCommentShowToUser = true;
                page.crmCommentsLoading = true;
            } else {
                page.crmCommentsLoading = false;
                page.crmCommentsError = message || "Не удалось сохранить комментарий.";
            }
        }
    }

    function openParticipant(id) {
        detailUserId = id;
        detail = controller.participantDetail(id);
        editingNoteId = -1;
        noteInput.text = "";
        undoVisible = false;
        undoNote = null;
        crmComments = [];
        crmCommentsLoading = detail.id !== undefined;
        crmCommentsError = "";
        editingCrmCommentId = -1;
        crmCommentShowToUser = true;
        detailOpen = detail.id !== undefined;
        if (detailOpen)
            controller.loadParticipantComments(id);
    }

    function closeParticipant() {
        detailOpen = false;
        editingNoteId = -1;
        noteInput.text = "";
        undoVisible = false;
        undoNote = null;
        crmComments = [];
        crmCommentsLoading = false;
        crmCommentsError = "";
        editingCrmCommentId = -1;
        crmCommentShowToUser = true;
    }

    function applyExternalSearch(value) {
        page.clearSelection();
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

    function openCreateParticipant() {
        participantEditor.openCreate();
    }

    function crmTagIds() {
        const ids = [];
        const tags = page.detail.tags || [];
        for (let i = 0; i < tags.length; ++i) {
            if (!tags[i].local && tags[i].id > 0)
                ids.push(tags[i].id);
        }
        return ids;
    }

    function openCrmTags() {
        const selection = {};
        const ids = page.crmTagIds();
        for (let i = 0; i < ids.length; ++i)
            selection[ids[i]] = true;
        page.crmTagSelection = selection;

        const tags = controller.crmTags();
        tags.sort(function(left, right) {
            const leftSelected = selection[left.id] ? 1 : 0;
            const rightSelected = selection[right.id] ? 1 : 0;
            if (leftSelected !== rightSelected)
                return rightSelected - leftSelected;
            return left.name.localeCompare(right.name);
        });
        crmTagList.model = tags;
        crmTagPopup.open();
    }

    function toggleCrmTag(tagId) {
        const selection = Object.assign({}, page.crmTagSelection);
        if (selection[tagId])
            delete selection[tagId];
        else
            selection[tagId] = true;
        page.crmTagSelection = selection;
    }

    function applyCrmTags() {
        const ids = Object.keys(page.crmTagSelection).map(Number);
        controller.setParticipantCrmTags(page.detail.id, ids);
        crmTagPopup.close();
    }

    function removeCrmTag(tagId) {
        const ids = page.crmTagIds().filter(function(id) { return id !== tagId; });
        controller.setParticipantCrmTags(page.detail.id, ids);
    }

    function openParticipantEditor() {
        if (!page.detail.id)
            return;
        participantEditor.openEdit(page.detail);
    }

    function requestDeleteParticipant() {
        if (!page.detail.id)
            return;
        page.pendingDeleteParticipantId = page.detail.id;
        deleteParticipantDialog.ask(
            "Удалить участника?",
            "Карточка «" + (page.detail.name || "Без имени") + "» будет удалена из CRM "
            + "и локальной базы. Локальные заметки тоже будут удалены.",
            "Удалить", true);
    }

    function confirmDeleteParticipant() {
        if (page.pendingDeleteParticipantId <= 0)
            return;
        controller.deleteParticipant(page.pendingDeleteParticipantId);
    }

    function toggleDetailWork() {
        if (!detail.id)
            return;
        controller.setParticipantsInWork([detail.id], !detail.inWork);
        refreshDetail();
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

    function addOrUpdateCrmComment() {
        const body = crmCommentInput.text.trim();
        if (body.length === 0)
            return;

        if (editingCrmCommentId >= 0)
            controller.updateParticipantComment(editingCrmCommentId, detailUserId, body,
                                                crmCommentShowToUser);
        else
            controller.addParticipantComment(detailUserId, body, crmCommentShowToUser);
    }

    function editCrmComment(comment) {
        editingCrmCommentId = comment.id;
        crmCommentInput.text = comment.body;
        crmCommentShowToUser = comment.showToUser;
        crmCommentInput.forceActiveFocus();
    }

    function cancelCrmCommentEdit() {
        editingCrmCommentId = -1;
        crmCommentInput.text = "";
    }

    function requestDeleteCrmComment(comment) {
        pendingDeleteCrmCommentId = comment.id;
        deleteCrmCommentDialog.ask(
            "Удалить комментарий CRM?",
            "Комментарий будет удалён из CRM и станет недоступен другим сотрудникам.",
            "Удалить", true);
    }

    function confirmDeleteCrmComment() {
        if (pendingDeleteCrmCommentId <= 0)
            return;
        controller.deleteParticipantComment(pendingDeleteCrmCommentId, detailUserId);
        pendingDeleteCrmCommentId = 0;
    }

    function reloadCrmComments() {
        if (detailUserId <= 0)
            return;
        crmCommentsLoading = true;
        crmCommentsError = "";
        controller.loadParticipantComments(detailUserId);
    }

    readonly property var allColumns: {
        const base = [
            { key: "name", title: "ФИО", weight: 2.6 },
            { key: "city", title: "Город", weight: 1.25 },
            { key: "age", title: "Возр.", fullTitle: "Возраст", weight: 0.75,
              align: Text.AlignRight },
            { key: "sex", title: "Пол", weight: 1.0 },
            { key: "status", title: "Статус", fullTitle: "Статус клиента", weight: 1.35 },
            { key: "advSource", title: "Источник", weight: 1.25 },
            { key: "tags", title: "Теги", weight: 1.9 },
            { key: "notes", title: "Зам.", fullTitle: "Заметки", weight: 0.75,
              align: Text.AlignCenter },
            { key: "inWork", title: "Работа", fullTitle: "В работе", weight: 0.8,
              align: Text.AlignCenter }
        ];
        if (controller.searchAllUsers)
            base.splice(1, 0, { key: "isProject", title: "Проект", fullTitle: "В проекте",
                                weight: 0.85, align: Text.AlignCenter });
        return base;
    }

    readonly property var columns: {
        const visible = [];
        for (let i = 0; i < allColumns.length; ++i) {
            const column = allColumns[i];
            if (column.key === "name" || !hiddenColumns[column.key])
                visible.push(column);
        }
        return visible;
    }

    readonly property real totalWeight: {
        let total = 0;
        for (let i = 0; i < columns.length; ++i)
            total += page.weightFor(columns[i].key);
        return total || 1;
    }

    readonly property var cityOptions: [{ value: "all", label: "Все города" }]
                                       .concat(page.filterOptions.cities.map(function(city) {
        return { value: city, label: city };
    }))
    readonly property var statusOptions: [{ value: "all", label: "Любой статус" }]
                                         .concat(page.filterOptions.statuses.map(function(status) {
        return { value: status, label: status };
    }))
    readonly property var sourceOptions: [{ value: "all", label: "Любой источник" }]
                                         .concat(page.filterOptions.sources.map(function(source) {
        return { value: source, label: source };
    }))
    readonly property var ageOptions: [
        { value: "all", label: "Любой возраст" },
        { value: "under18", label: "До 18" },
        { value: "18-24", label: "18–24" },
        { value: "25-34", label: "25–34" },
        { value: "35-44", label: "35–44" },
        { value: "45-54", label: "45–54" },
        { value: "55-64", label: "55–64" },
        { value: "65+", label: "65+" },
        { value: "unknown", label: "Не указан" }
    ]
    readonly property var sexOptions: [
        { value: "all", label: "Любой пол" },
        { value: "male", label: "Мужской" },
        { value: "female", label: "Женский" },
        { value: "unknown", label: "Не указан" }
    ]
    readonly property var contactOptions: [
        { value: "all", label: "Любые" },
        { value: "yes", label: "С контактами" },
        { value: "no", label: "Без контактов" }
    ]
    readonly property var notesOptions: [
        { value: "all", label: "Любые" },
        { value: "yes", label: "С заметками" },
        { value: "no", label: "Без заметок" }
    ]
    readonly property var createdOptions: [
        { value: "all", label: "За всё время" },
        { value: "30", label: "За 30 дней" },
        { value: "90", label: "За 90 дней" },
        { value: "365", label: "За год" }
    ]
    readonly property var workOptions: [
        { value: "all", label: "Любая" },
        { value: "yes", label: "В работе" },
        { value: "no", label: "Не в работе" }
    ]

    readonly property var views: builtInViews().concat(savedViews)

    function defaultFilters() {
        return {
            city: "all",
            age: "all",
            sex: "all",
            status: "all",
            source: "all",
            contacts: "all",
            notes: "all",
            created: "all",
            work: "all"
        };
    }

    function builtInViews() {
        return [
            {
                id: "preset-all",
                name: "Все участники",
                hint: "Сбросить фильтры",
                search: "",
                allUsers: false,
                filters: defaultFilters(),
                sortKey: "name",
                sortAscending: true
            },
            {
                id: "preset-no-contacts",
                name: "Без контактов",
                hint: "Нет телефона и email",
                search: "",
                allUsers: false,
                filters: Object.assign(defaultFilters(), { contacts: "no" }),
                sortKey: "name",
                sortAscending: true
            },
            {
                id: "preset-new",
                name: "Новые за месяц",
                hint: "Созданы за последние 30 дней",
                search: "",
                allUsers: false,
                filters: Object.assign(defaultFilters(), { created: "30" }),
                sortKey: "createdAt",
                sortAscending: false
            },
            {
                id: "preset-notes",
                name: "С заметками",
                hint: "Есть локальные заметки",
                search: "",
                allUsers: false,
                filters: Object.assign(defaultFilters(), { notes: "yes" }),
                sortKey: "name",
                sortAscending: true
            },
            {
                id: "preset-work",
                name: "В работе",
                hint: "Отмечены куратором",
                search: "",
                allUsers: false,
                filters: Object.assign(defaultFilters(), { work: "yes" }),
                sortKey: "name",
                sortAscending: true
            }
        ];
    }

    function loadUiState() {
        try {
            const hidden = JSON.parse(tableSettings.hiddenColumnsJson);
            if (Array.isArray(hidden)) {
                const map = {};
                for (let i = 0; i < hidden.length; ++i)
                    map[hidden[i]] = true;
                page.hiddenColumns = map;
            }
        } catch (error) {
            page.hiddenColumns = {};
        }

        try {
            const weights = JSON.parse(tableSettings.columnWeightsJson);
            if (weights && typeof weights === "object")
                page.columnWeights = weights;
        } catch (error) {
            page.columnWeights = {};
        }

        try {
            const views = JSON.parse(tableSettings.savedViewsJson);
            if (Array.isArray(views))
                page.savedViews = views;
        } catch (error) {
            page.savedViews = [];
        }

        page.uiReady = true;
        refreshFilterOptions();
    }

    function persistColumns() {
        if (!page.uiReady)
            return;
        const hidden = [];
        for (const key in page.hiddenColumns) {
            if (page.hiddenColumns[key])
                hidden.push(key);
        }
        tableSettings.hiddenColumnsJson = JSON.stringify(hidden);
        tableSettings.columnWeightsJson = JSON.stringify(page.columnWeights);
    }

    function persistViews() {
        if (!page.uiReady)
            return;
        tableSettings.savedViewsJson = JSON.stringify(page.savedViews);
    }

    function weightFor(key) {
        const stored = page.columnWeights[key];
        if (typeof stored === "number" && stored > 0)
            return stored;
        for (let i = 0; i < page.allColumns.length; ++i) {
            if (page.allColumns[i].key === key)
                return page.allColumns[i].weight;
        }
        return 1;
    }

    function columnWidth(key) {
        return tableCard.columnsWidth * page.weightFor(key) / page.totalWeight;
    }

    function toggleColumn(key) {
        if (key === "name")
            return;
        const map = Object.assign({}, page.hiddenColumns);
        if (map[key])
            delete map[key];
        else
            map[key] = true;
        page.hiddenColumns = map;
        persistColumns();
    }

    function resetColumns() {
        page.hiddenColumns = ({});
        page.columnWeights = ({});
        persistColumns();
    }

    function resizeColumn(key, neighborKey, startWeight, startNeighborWeight,
                          startTotal, delta) {
        if (!neighborKey)
            return;
        const tableWidth = Math.max(1, tableCard.columnsWidth);
        const minimum = 0.35;
        let target = startWeight + delta * startTotal / tableWidth;
        target = Math.max(minimum,
                          Math.min(target, startWeight + startNeighborWeight - minimum));
        const weights = Object.assign({}, page.columnWeights);
        weights[key] = target;
        weights[neighborKey] = startWeight + startNeighborWeight - target;
        page.columnWeights = weights;
    }

    function toggleSort(key) {
        if (controller.sortKey === key)
            controller.setSort(key, !controller.sortAscending);
        else
            controller.setSort(key, true);
    }

    function refreshFilterOptions() {
        page.filterOptions = controller.filterOptions();
    }

    function openFilters() {
        page.filterDraft = controller.participantFilters;
        filtersPopup.open();
    }

    function applyFilters() {
        page.clearSelection();
        controller.setParticipantFilters(page.filterDraft);
        filtersPopup.close();
    }

    function resetFilters() {
        page.filterDraft = page.defaultFilters();
        page.clearSelection();
        controller.setParticipantFilters(page.filterDraft);
        filtersPopup.close();
    }

    function setSearchScope(allUsers) {
        page.clearSelection();
        controller.setSearchAllUsers(allUsers);
    }

    function selectedIdList() {
        return Object.keys(page.selectedIds).map(Number);
    }

    function toggleSelection(id) {
        const map = Object.assign({}, page.selectedIds);
        if (map[id])
            delete map[id];
        else
            map[id] = true;
        page.selectedIds = map;
    }

    function clearSelection() {
        page.selectedIds = ({});
    }

    function toggleSelectAll() {
        if (page.allFilteredSelected) {
            page.selectedIds = ({});
            return;
        }
        const ids = controller.participantIds();
        const map = {};
        for (let i = 0; i < ids.length; ++i)
            map[ids[i]] = true;
        page.selectedIds = map;
    }

    function setInWork(inWork) {
        if (page.selectedCount === 0)
            return;
        controller.setParticipantsInWork(page.selectedIdList(), inWork);
        page.clearSelection();
    }

    function assignTag(tagId) {
        if (page.selectedCount === 0)
            return;
        if (controller.addLocalTagToParticipants(page.selectedIdList(), tagId)) {
            page.clearSelection();
            tagPopup.close();
        }
    }

    function openSelectionExport() {
        page.pendingSelectionIds = page.selectedIdList();
        selectionSaveDialog.open();
    }

    function saveCurrentView(name) {
        const viewName = name.trim();
        if (viewName.length === 0)
            return;
        const hidden = [];
        for (const key in page.hiddenColumns) {
            if (page.hiddenColumns[key])
                hidden.push(key);
        }
        const view = {
            id: "user-" + Date.now(),
            name: viewName,
            search: searchField.text,
            allUsers: controller.searchAllUsers,
            filters: controller.participantFilters,
            sortKey: controller.sortKey,
            sortAscending: controller.sortAscending,
            hiddenColumns: hidden,
            columnWeights: page.columnWeights
        };
        const views = page.savedViews.slice();
        views.push(view);
        page.savedViews = views;
        persistViews();
        saveViewPopup.close();
        viewsPopup.close();
    }

    function deleteSavedView(id) {
        page.savedViews = page.savedViews.filter(function(view) {
            return view.id !== id;
        });
        persistViews();
    }

    function applyView(view) {
        if (!view)
            return;
        page.clearSelection();
        page.suppressSearch = true;
        searchField.text = view.search || "";
        page.suppressSearch = false;
        searchTimer.stop();
        controller.applyParticipantView({
            search: view.search || "",
            allUsers: view.allUsers !== undefined ? view.allUsers : false,
            filters: view.filters || page.defaultFilters(),
            sortKey: view.sortKey || "relevance",
            sortAscending: view.sortAscending !== undefined ? view.sortAscending : true
        });
        if (view.hiddenColumns !== undefined) {
            const map = {};
            for (let i = 0; i < view.hiddenColumns.length; ++i)
                map[view.hiddenColumns[i]] = true;
            page.hiddenColumns = map;
        }
        if (view.columnWeights !== undefined && view.columnWeights)
            page.columnWeights = view.columnWeights;
        persistColumns();
        viewsPopup.close();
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
        if (key === "inWork")
            return item.inWork ? "Да" : "—";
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
                    onClicked: page.setSearchScope(false)
                    ToolTip.visible: hovered
                    ToolTip.text: "Искать только среди участников проекта"
                }

                PillButton {
                    text: "Вся CRM"
                    active: controller.searchAllUsers
                    onClicked: page.setSearchScope(true)
                    ToolTip.visible: hovered
                    ToolTip.text: "Искать по всем пользователям в локальной базе CRM"
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            AppTextField {
                id: searchField
                objectName: "participantSearch"
                Layout.fillWidth: true
                Layout.minimumWidth: 180
                placeholderText: controller.searchAllUsers
                                 ? "Вся CRM: ФИО, контакты, теги"
                                 : "ФИО, телефон, email, город, теги"
                onTextChanged: {
                    if (!page.suppressSearch) {
                        page.clearSelection();
                        searchTimer.restart();
                    }
                }
            }

            AppButton {
                text: controller.activeFilterCount > 0
                      ? "Фильтры · " + controller.activeFilterCount
                      : "Фильтры"
                kind: controller.activeFilterCount > 0 ? "primary" : "secondary"
                compact: true
                onClicked: page.openFilters()
            }

            AppButton {
                text: "Представления"
                kind: "secondary"
                compact: true
                onClicked: viewsPopup.open()
            }

            AppButton {
                text: "Колонки"
                kind: "secondary"
                compact: true
                onClicked: columnsPopup.open()
            }

            AppButton {
                text: "Экспорт"
                kind: "secondary"
                compact: true
                enabled: controller.participantTotal > 0
                onClicked: saveDialog.open()
            }

            AppButton {
                text: "Добавить"
                compact: true
                enabled: controller.apiKeyConfigured
                onClicked: participantEditor.openCreate()
                ToolTip.visible: hovered && !controller.apiKeyConfigured
                ToolTip.text: "Укажите API-ключ CRM в настройках"
            }
        }

        Card {
            id: tableCard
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
                            onClicked: tagPopup.open()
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
                        width: tableCard.tableWidth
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
                                        startX = mapToItem(tableCard, mouse.x, 0).x;
                                    }

                                    onPositionChanged: function(mouse) {
                                        if (pressed) {
                                            page.resizeColumn(
                                                modelData.key, neighborKey,
                                                startWeight, startNeighborWeight,
                                                startTotal,
                                                mapToItem(tableCard, mouse.x, 0).x - startX);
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
                                width: tableCard.tableWidth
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
                                    width: 16
                                    height: 16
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

    Popup {
        id: filtersPopup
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
                        currentValue: page.filterDraft.city || "all"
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
                        currentValue: page.filterDraft.age || "all"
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
                        currentValue: page.filterDraft.sex || "all"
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
                        currentValue: page.filterDraft.status || "all"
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
                        currentValue: page.filterDraft.source || "all"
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
                        currentValue: page.filterDraft.contacts || "all"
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
                        currentValue: page.filterDraft.notes || "all"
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
                        currentValue: page.filterDraft.created || "all"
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
                        currentValue: page.filterDraft.work || "all"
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

    Popup {
        id: columnsPopup
        parent: Overlay.overlay
        width: 360
        implicitHeight: 470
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
            id: columnsContent
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            Text {
                text: "Колонки таблицы"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            Text {
                text: "Порядок меняется перетаскиванием разделителей в шапке."
                color: Theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                id: columnList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: page.allColumns
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    required property var modelData
                    width: columnList.width
                    height: 34
                    radius: 7
                    color: columnHover.hovered ? Theme.track : "transparent"
                    opacity: modelData.key === "name" ? 0.65 : 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 8

                        Rectangle {
                            width: 16
                            height: 16
                            radius: 4
                            color: modelData.key !== "name"
                                   && !page.hiddenColumns[modelData.key]
                                   ? Theme.button : "transparent"
                            border.width: 1
                            border.color: modelData.key !== "name"
                                          && !page.hiddenColumns[modelData.key]
                                          ? Theme.button : Theme.border

                            Text {
                                anchors.centerIn: parent
                                visible: modelData.key === "name"
                                         || !page.hiddenColumns[modelData.key]
                                text: "✓"
                                color: modelData.key === "name"
                                       ? Theme.muted : Theme.buttonText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                            }
                        }

                        Text {
                            text: modelData.fullTitle || modelData.title
                            color: Theme.text
                            font.pixelSize: 12
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        Text {
                            visible: modelData.key === "name"
                            text: "обязательная"
                            color: Theme.muted
                            font.pixelSize: 9
                        }
                    }

                    HoverHandler {
                        id: columnHover
                        cursorShape: modelData.key === "name"
                                     ? Qt.ArrowCursor : Qt.PointingHandCursor
                    }

                    TapHandler {
                        enabled: modelData.key !== "name"
                        onTapped: page.toggleColumn(modelData.key)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4

                AppButton {
                    text: "Сбросить"
                    kind: "secondary"
                    compact: true
                    onClicked: page.resetColumns()
                }

                Item {
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Готово"
                    compact: true
                    onClicked: columnsPopup.close()
                }
            }
        }
    }

    Popup {
        id: viewsPopup
        parent: Overlay.overlay
        width: 430
        implicitHeight: 460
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
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: "Представления"
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Закрыть"
                    kind: "ghost"
                    compact: true
                    onClicked: viewsPopup.close()
                }
            }

            Text {
                text: "Сохраняют поиск, фильтры, сортировку и набор колонок."
                color: Theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                id: viewsList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: page.views
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    required property int index
                    required property var modelData

                    width: viewsList.width
                    height: 56
                    radius: 8
                    color: viewHover.hovered ? Theme.track : "transparent"

                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.applyView(modelData)
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 1

                        Text {
                            text: modelData.name
                            color: Theme.text
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: modelData.hint || (modelData.allUsers ? "Вся CRM" : "Проект")
                            color: Theme.muted
                            font.pixelSize: 10
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: String(modelData.id).startsWith("user-")
                        text: "×"
                        color: deleteViewHover.hovered ? Theme.danger : Theme.muted
                        font.pixelSize: 16

                        HoverHandler {
                            id: deleteViewHover
                            cursorShape: Qt.PointingHandCursor
                        }

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -6
                            onClicked: page.deleteSavedView(modelData.id)
                        }
                    }

                    HoverHandler {
                        id: viewHover
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }

            AppButton {
                text: "Сохранить текущее представление"
                kind: "secondary"
                compact: true
                Layout.fillWidth: true
                onClicked: {
                    viewsPopup.close();
                    saveViewPopup.open();
                }
            }
        }
    }

    Popup {
        id: saveViewPopup
        parent: Overlay.overlay
        width: 400
        implicitHeight: saveViewContent.implicitHeight + 36
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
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
            id: saveViewContent
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            Text {
                text: "Новое представление"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }

            AppTextField {
                id: viewNameField
                Layout.fillWidth: true
                placeholderText: "Например, «Мои новые участники»"
                onAccepted: page.saveCurrentView(text)
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 8

                Item {
                    Layout.fillWidth: true
                }

                AppButton {
                    text: "Отмена"
                    kind: "secondary"
                    compact: true
                    onClicked: saveViewPopup.close()
                }

                AppButton {
                    text: "Сохранить"
                    compact: true
                    enabled: viewNameField.text.trim().length > 0
                    onClicked: page.saveCurrentView(viewNameField.text)
                }
            }
        }

        onOpened: {
            viewNameField.text = "";
            Qt.callLater(function() { viewNameField.forceActiveFocus(); });
        }
    }

    Popup {
        id: crmTagPopup
        parent: Overlay.overlay
        width: 420
        implicitHeight: 500
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 0
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round(Math.max(24, (parent.height - height) / 2)) : 40

        background: Rectangle {
            color: Theme.card
            radius: Theme.radius
            border.width: 1
            border.color: Theme.border
        }

        contentItem: ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: "Теги CRM"
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }

                Text {
                    text: Object.keys(page.crmTagSelection).length
                    color: Theme.muted
                    font.pixelSize: 10
                }

                AppButton {
                    text: "Закрыть"
                    kind: "ghost"
                    compact: true
                    onClicked: crmTagPopup.close()
                }
            }

            Text {
                text: "Изменения сохраняются в CRM «Мой Класс»."
                color: Theme.muted
                font.pixelSize: 10
                Layout.fillWidth: true
            }

            AppTextField {
                id: crmTagFilter
                Layout.fillWidth: true
                placeholderText: "Найти тег"
            }

            ListView {
                id: crmTagList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    id: crmTagRow
                    required property int index
                    required property var modelData

                    readonly property bool selected: !!page.crmTagSelection[modelData.id]
                    width: crmTagList.width
                    height: modelData.name.toLocaleLowerCase()
                            .indexOf(crmTagFilter.text.trim().toLocaleLowerCase()) >= 0
                            ? 38 : 0
                    visible: height > 0
                    radius: 7
                    color: tagRowHover.hovered ? Theme.track : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 8

                        Rectangle {
                            width: 16
                            height: 16
                            radius: 4
                            color: crmTagRow.selected ? Theme.button : "transparent"
                            border.width: 1
                            border.color: crmTagRow.selected ? Theme.button : Theme.border

                            Text {
                                anchors.centerIn: parent
                                visible: crmTagRow.selected
                                text: "✓"
                                color: Theme.buttonText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                            }
                        }

                        Text {
                            text: modelData.name
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            visible: modelData.project === true
                            text: "проект"
                            color: Theme.accent
                            font.pixelSize: 9
                        }
                    }

                    HoverHandler {
                        id: tagRowHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: page.toggleCrmTag(modelData.id)
                    }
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
                    onClicked: crmTagPopup.close()
                }

                AppButton {
                    text: "Сохранить"
                    compact: true
                    enabled: !controller.participantMutationBusy
                    onClicked: page.applyCrmTags()
                }
            }
        }

        onOpened: crmTagFilter.text = ""
    }

    Popup {
        id: tagPopup
        parent: Overlay.overlay
        width: 380
        implicitHeight: 440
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
            anchors.fill: parent
            anchors.margins: 18
            spacing: 10

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: "Добавить тег"
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }

                Text {
                    text: "Выбрано: " + page.selectedCount
                    color: Theme.muted
                    font.pixelSize: 10
                }
            }

            AppTextField {
                id: tagFilterField
                Layout.fillWidth: true
                placeholderText: "Найти тег"
            }

            Text {
                text: "Тег добавляется локально и не меняет данные CRM."
                color: Theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ListView {
                id: tagList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: controller.tags
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    required property int index
                    required property string name
                    required property int tagId

                    width: tagList.width
                    height: name.toLocaleLowerCase().indexOf(tagFilterField.text.trim().toLocaleLowerCase()) >= 0
                            ? 36 : 0
                    visible: height > 0
                    radius: 7
                    color: tagHover.hovered ? Theme.track : "transparent"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        text: name
                        color: Theme.text
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                    }

                    HoverHandler {
                        id: tagHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: page.assignTag(tagId)
                    }
                }
            }

            AppButton {
                text: "Отмена"
                kind: "secondary"
                compact: true
                Layout.fillWidth: true
                onClicked: tagPopup.close()
            }
        }

        onOpened: tagFilterField.text = ""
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
        sequence: "Ctrl+N"
        enabled: page.visible && controller.apiKeyConfigured && !participantEditor.opened
        onActivated: participantEditor.openCreate()
    }

    Shortcut {
        sequence: "Escape"
        enabled: page.detailOpen && !deleteNoteDialog.opened && !filtersPopup.opened
                 && !columnsPopup.opened && !viewsPopup.opened && !saveViewPopup.opened
                 && !tagPopup.opened && !participantEditor.opened
                 && !deleteParticipantDialog.opened && !deleteCrmCommentDialog.opened
        onActivated: page.closeParticipant()
    }

    ParticipantEditor {
        id: participantEditor

        onSaveRequested: function(data) {
            participantEditor.busy = true;
            if (participantEditor.editing)
                controller.updateParticipant(participantEditor.userId, data);
            else
                controller.createParticipant(data);
        }
    }

    ConfirmDialog {
        id: deleteParticipantDialog
        title: "Удалить участника?"
        confirmText: "Удалить"
        danger: true
        onConfirmed: page.confirmDeleteParticipant()
    }

    ConfirmDialog {
        id: deleteNoteDialog
        title: "Удалить заметку?"
        text: "Заметку можно будет восстановить в течение нескольких секунд после удаления."
        confirmText: "Удалить"
        danger: true
        onConfirmed: page.confirmDeleteNote()
    }

    ConfirmDialog {
        id: deleteCrmCommentDialog
        title: "Удалить комментарий CRM?"
        text: "Комментарий будет удалён из CRM."
        confirmText: "Удалить"
        danger: true
        onConfirmed: page.confirmDeleteCrmComment()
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

    FileDialog {
        id: selectionSaveDialog
        title: "Экспорт выбранных участников"
        fileMode: FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        currentFile: "participants-selection-"
                     + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".csv"
        onAccepted: controller.exportCsvSelection(page.pendingSelectionIds, selectedFile)
    }
}
