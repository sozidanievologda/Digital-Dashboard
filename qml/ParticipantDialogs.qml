import QtQuick
import QtQuick.Dialogs

Item {
    id: root

    property Item page
    readonly property bool anyOpen: deleteParticipantDialog.opened
                                    || deleteNoteDialog.opened
                                    || deleteCrmCommentDialog.opened

    signal deleteParticipantConfirmed()
    signal deleteNoteConfirmed()
    signal deleteCrmCommentConfirmed()
    signal participantsFileSelected(url file)
    signal selectionFileSelected(url file)

    function askDeleteParticipant(title, text, confirmText, danger) {
        deleteParticipantDialog.ask(title, text, confirmText, danger);
    }
    function askDeleteCrmComment(title, text, confirmText, danger) {
        deleteCrmCommentDialog.ask(title, text, confirmText, danger);
    }
    function openDeleteNote() { deleteNoteDialog.open(); }
    function openParticipantsFile() { saveDialog.open(); }
    function openSelectionFile() { selectionSaveDialog.open(); }

    ConfirmDialog {
        id: deleteParticipantDialog
        title: "Удалить участника?"
        confirmText: "Удалить"
        danger: true
        onConfirmed: root.deleteParticipantConfirmed()
    }

    ConfirmDialog {
        id: deleteNoteDialog
        title: "Удалить заметку?"
        text: "Заметку можно будет восстановить в течение нескольких секунд после удаления."
        confirmText: "Удалить"
        danger: true
        onConfirmed: root.deleteNoteConfirmed()
    }

    ConfirmDialog {
        id: deleteCrmCommentDialog
        title: "Удалить комментарий CRM?"
        text: "Комментарий будет удалён из CRM."
        confirmText: "Удалить"
        danger: true
        onConfirmed: root.deleteCrmCommentConfirmed()
    }

    FileDialog {
        id: saveDialog
        title: "Экспорт участников"
        fileMode: FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        currentFile: "participants-" + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".csv"
        onAccepted: root.participantsFileSelected(selectedFile)
    }

    FileDialog {
        id: selectionSaveDialog
        title: "Экспорт выбранных участников"
        fileMode: FileDialog.SaveFile
        nameFilters: ["CSV (*.csv)"]
        defaultSuffix: "csv"
        currentFile: "participants-selection-"
                     + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".csv"
        onAccepted: root.selectionFileSelected(selectedFile)
    }
}
