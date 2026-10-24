import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Chooses an album (the last used one is preselected) or creates a new one right here.
Kirigami.Dialog {
    id: dialog

    property var ids: []
    property var albumList: []
    property int newIndex: albumList.length // the "New album" entry comes last

    title: i18n("Add to album")
    standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
    padding: Kirigami.Units.largeSpacing

    function refresh(): void {
        albumList = AlbumController.albumModelNames();
        const last = AlbumController.albumName(AlbumController.lastUsedAlbum);
        const at = albumList.indexOf(last);
        choice.currentIndex = at >= 0 ? at : (albumList.length > 0 ? 0 : albumList.length);
    }
    onAboutToShow: refresh()
    onOpened: if (choice.currentIndex === dialog.newIndex) nameField.forceActiveFocus()

    onAccepted: {
        let id = 0;
        if (choice.currentIndex === dialog.newIndex) {
            id = AlbumController.createAlbum(nameField.text);
        } else {
            id = albumIds()[choice.currentIndex];
        }
        if (id > 0) {
            AlbumController.addToAlbum(id, ids);
        }
    }

    function albumIds(): var {
        // names are unique enough for the dialog; map back through the controller's order
        return AlbumController.albumIds();
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        implicitWidth: Kirigami.Units.gridUnit * 20

        QQC2.ComboBox {
            id: choice
            Layout.fillWidth: true
            model: dialog.albumList.concat([i18n("New album…")])
        }
        QQC2.TextField {
            id: nameField
            Layout.fillWidth: true
            visible: choice.currentIndex === dialog.newIndex
            placeholderText: i18n("Album name")
            onAccepted: dialog.accept()
        }
    }
}
