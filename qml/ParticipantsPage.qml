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
                page.participantDetailPanel.crmCommentText = "";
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
        participantDetailPanel.noteText = "";
        participantDetailPanel.crmCommentText = "";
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
        participantDetailPanel.noteText = "";
        participantDetailPanel.crmCommentText = "";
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
            dialogs.openParticipantsFile();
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
        crmTagPopup.openWith(tags);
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
        dialogs.askDeleteParticipant(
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
        const body = participantDetailPanel.noteText.trim();
        if (body.length === 0)
            return;

        let ok = false;
        if (editingNoteId >= 0)
            ok = controller.updateParticipantNote(editingNoteId, body);
        else
            ok = controller.addParticipantNote(detailUserId, body);

        if (ok) {
            participantDetailPanel.noteText = "";
            editingNoteId = -1;
            refreshDetail();
        }
    }

    function editNote(note) {
        editingNoteId = note.id;
        participantDetailPanel.noteText = note.body;
        participantDetailPanel.focusNote();
    }

    function cancelEditNote() {
        editingNoteId = -1;
        participantDetailPanel.noteText = "";
    }

    function requestDeleteNote(note) {
        pendingDeleteNoteId = note.id;
        pendingDeleteNoteBody = note.body;
        pendingDeleteNoteAuthor = note.author;
        dialogs.openDeleteNote();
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
        const body = participantDetailPanel.crmCommentText.trim();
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
        participantDetailPanel.crmCommentText = comment.body;
        crmCommentShowToUser = comment.showToUser;
        participantDetailPanel.focusComment();
    }

    function cancelCrmCommentEdit() {
        editingCrmCommentId = -1;
        participantDetailPanel.crmCommentText = "";
    }

    function requestDeleteCrmComment(comment) {
        pendingDeleteCrmCommentId = comment.id;
        dialogs.askDeleteCrmComment(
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
        return participantTable.columnsWidth * page.weightFor(key) / page.totalWeight;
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
        const tableWidth = Math.max(1, participantTable.columnsWidth);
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
        dialogs.openSelectionFile();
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
        viewsPopup.closeAll();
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
        viewsPopup.closeAll();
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
                onClicked: viewsPopup.openViews()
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
                onClicked: dialogs.openParticipantsFile()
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

        ParticipantTable {
            id: participantTable
            page: page
            searchText: searchField.text
            onTagRequested: tagPopup.open()
        }
    }

    ParticipantDetailPanel {
        id: participantDetailPanel
        page: page
    }

    ParticipantFiltersPopup {
        id: filtersPopup
        page: page
    }

    ParticipantColumnsPopup {
        id: columnsPopup
        page: page
    }

    ParticipantViewsPopup {
        id: viewsPopup
        page: page
    }

    ParticipantCrmTagsPopup {
        id: crmTagPopup
        page: page
    }

    ParticipantTagPopup {
        id: tagPopup
        page: page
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
        enabled: page.detailOpen && !dialogs.anyOpen && !filtersPopup.opened
                 && !columnsPopup.opened && !viewsPopup.anyOpen
                 && !tagPopup.opened && !participantEditor.opened
        onActivated: page.closeParticipant()
    }

    ParticipantDialogs {
        id: dialogs
        page: page
        onDeleteParticipantConfirmed: page.confirmDeleteParticipant()
        onDeleteNoteConfirmed: page.confirmDeleteNote()
        onDeleteCrmCommentConfirmed: page.confirmDeleteCrmComment()
        onParticipantsFileSelected: function(file) { controller.exportCsv(file); }
        onSelectionFileSelected: function(file) {
            controller.exportCsvSelection(page.pendingSelectionIds, file);
        }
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
}
