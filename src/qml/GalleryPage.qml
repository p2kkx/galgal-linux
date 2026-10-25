import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

Kirigami.Page {
    id: page

    property bool favoritesOnly: false
    property string tag: ""
    property real minConfidence: Settings.tagMinConfidence
    property string folder: ""
    property double albumId: 0
    property double personId: 0
    property bool searchMode: false
    property var bounds: null // {south, west, north, east}: only pictures inside (from the map)
    property string personName: ""
    property int mediaType: -1
    property string albumName: ""
    readonly property alias gridModel: model
    // Flat grid row of the clicked medium; the main window opens the viewer.
    signal openMedia(var gridModel, int gridRow)

    title: bounds ? i18n("Map selection") : searchMode ? i18n("Search") : mediaType === 1 ? i18n("Videos") : albumId > 0 ? albumName : personId > 0 ? personName : tag !== "" ? i18n("Tag: %1", tag) : folder !== "" ? folder.split("/").pop() : favoritesOnly ? i18n("Favorites") : i18n("Gallery")
    padding: 0

    MediaGridModel {
        id: model
        sortMode: Settings.sortMode
        favoritesOnly: page.favoritesOnly
        tag: page.tag
        minConfidence: page.minConfidence
        folder: page.folder
        albumId: page.albumId
        personId: page.personId
        mediaType: page.mediaType
        excludedFolders: Settings.excludedFolders
        Component.onCompleted: reload()
    }

    function runSearch(): void {
        if (page.searchMode) {
            model.setSearch(searchField.text, nameBox.checked, tagsBox.checked, peopleBox.checked, ocrBox.checked, fromField.text, toField.text);
        }
    }
    Timer {
        id: searchDelay
        interval: 250
        onTriggered: page.runSearch()
    }
    Component.onCompleted: if (page.bounds) { model.setBounds(page.bounds.south, page.bounds.west, page.bounds.north, page.bounds.east); } else if (page.searchMode) { SearchController.sync(); page.runSearch(); }
    Connections {
        target: SearchController
        function onIndexed() { page.runSearch(); }
    }

    header: QQC2.ToolBar {
        visible: page.searchMode || page.tag !== "" || page.folder !== ""
        contentItem: ColumnLayout {
          spacing: 0
          RowLayout {
            visible: page.searchMode
            Layout.fillWidth: true
            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: i18n("Search names, tags, people and text in pictures")
                onTextChanged: searchDelay.restart()
                Component.onCompleted: if (page.searchMode) forceActiveFocus()
            }
            QQC2.CheckBox { id: nameBox; text: i18n("Name"); checked: true; onToggled: searchDelay.restart() }
            QQC2.CheckBox { id: tagsBox; text: i18n("Tags"); checked: true; onToggled: searchDelay.restart() }
            QQC2.CheckBox { id: peopleBox; text: i18n("People"); checked: true; onToggled: searchDelay.restart() }
            QQC2.CheckBox { id: ocrBox; text: i18n("Text"); checked: true; onToggled: searchDelay.restart() }
            QQC2.TextField { id: fromField; implicitWidth: Kirigami.Units.gridUnit * 8; placeholderText: i18n("From (yyyy-mm-dd)"); onTextChanged: searchDelay.restart() }
            QQC2.TextField { id: toField; implicitWidth: Kirigami.Units.gridUnit * 8; placeholderText: i18n("To (yyyy-mm-dd)"); onTextChanged: searchDelay.restart() }
          }
          RowLayout {
            Layout.fillWidth: true
            visible: page.tag !== "" || page.folder !== ""
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Chip {
                visible: page.tag !== ""
                text: i18n("Tag: %1", page.tag)
                onRemoved: page.tag = ""
            }
            Kirigami.Chip {
                visible: page.folder !== ""
                text: i18n("Folder: %1", page.folder.split("/").pop())
                onRemoved: page.folder = ""
            }
            QQC2.Label {
                visible: page.tag !== ""
                text: i18n("Minimum confidence of automatic tags")
            }
            QQC2.Slider {
                visible: page.tag !== ""
                from: 0
                to: 1
                stepSize: 0.05
                value: page.minConfidence
                onPressedChanged: if (!pressed) { Settings.tagMinConfidence = value; Settings.save(); }
                onMoved: page.minConfidence = value
            }
            QQC2.Label {
                visible: page.tag !== ""
                text: Math.round(page.minConfidence * 100) + " %"
            }
            Item { Layout.fillWidth: true }
          }
        }
    }

    Connections {
        target: GalleryController
        function onLibraryChanged() { model.reload(); }
    }
    Connections {
        target: AlbumController
        function onAlbumsChanged() { if (page.albumId > 0) { model.reload(); } }
    }
    readonly property int unavailable: albumId > 0 ? AlbumController.unavailableCount(albumId) : 0
    Connections {
        target: model
        function onReloaded() { page.refreshUnavailable(); }
    }
    property int unavailableEntries: 0
    function refreshUnavailable(): void {
        unavailableEntries = albumId > 0 ? AlbumController.unavailableCount(albumId) : 0;
    }

    // Shows the medium in the unfiltered gallery: clears filters, opens its section, scrolls to it and selects it.
    property double pendingShow: 0
    function showMedia(id: double): void {
        const wait = tag !== "" || folder !== "" || model.mediaCount === 0;
        pendingShow = id;
        tag = "";
        folder = "";
        if (!wait) {
            finishShow();
        } // otherwise the model reloads first and onReloaded continues
    }
    function finishShow(): void {
        const id = pendingShow;
        pendingShow = 0;
        if (id === 0) {
            return;
        }
        model.revealMedia(id);
        Qt.callLater(() => {
            const row = model.rowForMedia(id);
            if (row >= 0) {
                grid.scrollToGridRow(row);
                model.selectIds([id], false);
            }
        });
    }
    Connections {
        target: model
        function onReloaded() { if (page.pendingShow !== 0) page.finishShow(); }
    }

    function setSort(mode: int): void {
        Settings.sortMode = mode;
        Settings.save();
    }

    function changeColumns(delta: int): void {
        Settings.columnCount = Math.max(2, Math.min(12, Settings.columnCount + delta));
        Settings.save();
    }

    // kids mode: no toolbar at all (the actions are refused by the controllers as well)
    globalToolBarStyle: KidsModeController.active ? Kirigami.ApplicationHeaderStyle.None : Kirigami.ApplicationHeaderStyle.Auto
    actions: [
        Kirigami.Action {
            text: page.favoritesOnly ? i18n("Remove from favorites") : i18n("Favorite")
            icon.name: page.favoritesOnly ? "non-starred-symbolic" : "starred-symbolic"
            visible: model.selectedCount > 0
            onTriggered: {
                GalleryController.setFavorite(model.selectedIds(), !page.favoritesOnly);
                model.clearSelection();
            }
        },
        Kirigami.Action {
            text: i18n("Add to album")
            icon.name: "bookmark-new"
            visible: model.selectedCount > 0
            onTriggered: { addToAlbum.ids = model.selectedIds(); addToAlbum.open(); }
        },
        Kirigami.Action {
            text: i18n("Rename album…")
            icon.name: "edit-rename"
            visible: page.albumId > 0
            onTriggered: { albumRenameField.text = page.albumName; albumRenameDialog.open(); }
        },
        Kirigami.Action {
            text: i18n("Export")
            icon.name: "document-export"
            visible: page.albumId > 0
            enabled: !AlbumController.exporting
            Kirigami.Action {
                text: i18n("As folder…")
                onTriggered: exportFolderDialog.open()
            }
            Kirigami.Action {
                text: i18n("As ZIP file…")
                onTriggered: exportZipDialog.open()
            }
        },
        Kirigami.Action {
            text: i18n("Cancel export")
            icon.name: "dialog-cancel"
            visible: AlbumController.exporting
            onTriggered: AlbumController.cancelExport()
        },
        Kirigami.Action {
            text: i18n("Delete album…")
            icon.name: "edit-delete"
            visible: page.albumId > 0
            onTriggered: albumDeleteDialog.open()
        },
        Kirigami.Action {
            text: i18n("Remove from album")
            icon.name: "list-remove"
            visible: page.albumId > 0 && model.selectedCount > 0
            onTriggered: { AlbumController.removeFromAlbum(page.albumId, model.selectedIds()); model.clearSelection(); model.reload(); }
        },
        Kirigami.Action {
            text: i18n("Share…")
            icon.name: "emblem-shared-symbolic"
            visible: model.selectedCount > 0 && ShareController.available
            onTriggered: shareDialog.shareIds(model.selectedIds())
        },
        Kirigami.Action {
            text: i18n("Set location…")
            icon.name: "mark-location"
            visible: model.selectedCount > 0
            onTriggered: { locationField.text = ""; locationDialog.open(); locationField.forceActiveFocus(); }
        },
        Kirigami.Action {
            text: i18n("Tags…")
            icon.name: "tag"
            visible: model.selectedCount > 0
            shortcut: "T"
            onTriggered: { tagField.text = ""; tagDialog.open(); tagField.forceActiveFocus(); }
        },
        Kirigami.Action {
            enabled: !KidsModeController.active
            text: i18n("Delete")
            icon.name: "edit-delete"
            visible: model.selectedCount > 0
            shortcut: "Delete"
            onTriggered: {
                const ids = model.selectedIds();
                const kind = NextcloudController.cloudKind(ids);
                if (kind > 0) {
                    cloudDeleteDialog.ids = ids;
                    cloudDeleteDialog.kind = kind;
                    cloudDeleteDialog.open();
                } else {
                    deleteDialog.ids = ids;
                    deleteDialog.open();
                }
            }
        },
        Kirigami.Action {
            text: i18n("Save locally")
            icon.name: "folder-download"
            visible: model.selectedCount > 0 && NextcloudController.connected
            onTriggered: { NextcloudController.saveLocally(model.selectedIds()); model.clearSelection(); }
        },
        Kirigami.Action {
            text: i18n("Sort")
            icon.name: "view-sort"
            Kirigami.Action {
                text: i18n("Smart date")
                icon.name: Settings.sortMode === 0 ? "checkmark" : ""
                onTriggered: page.setSort(0)
            }
            Kirigami.Action {
                text: i18n("Date taken (EXIF)")
                icon.name: Settings.sortMode === 1 ? "checkmark" : ""
                onTriggered: page.setSort(1)
            }
            Kirigami.Action {
                text: i18n("File created")
                icon.name: Settings.sortMode === 2 ? "checkmark" : ""
                onTriggered: page.setSort(2)
            }
            Kirigami.Action {
                text: i18n("File modified")
                icon.name: Settings.sortMode === 3 ? "checkmark" : ""
                onTriggered: page.setSort(3)
            }
            Kirigami.Action {
                text: i18n("Name")
                icon.name: Settings.sortMode === 4 ? "checkmark" : ""
                onTriggered: page.setSort(4)
            }
        },
        Kirigami.Action {
            text: i18n("Rescan")
            icon.name: "view-refresh"
            enabled: !GalleryController.scanning
            onTriggered: GalleryController.rescan()
        }
    ]

    Shortcut { sequences: ["F5"]; onActivated: GalleryController.rescan() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: page.changeColumns(-1) }
    Shortcut { sequences: ["Ctrl+-"]; onActivated: page.changeColumns(1) }
    Shortcut { sequences: ["Escape"]; onActivated: model.clearSelection() }
    Shortcut {
        sequences: ["Space"]
        enabled: model.selectedCount > 0
        onActivated: page.openMedia(model, model.rowForMedia(model.selectedIds()[0]))
    }

    Kirigami.PromptDialog {
        id: tagDialog
        title: i18n("Add tags")
        subtitle: i18n("Separate several tags with “;”.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: { TagController.addTags(model.selectedIds(), tagField.text); model.clearSelection(); }
        onOpened: tagField.forceActiveFocus()

        QQC2.TextField {
            id: tagField
            placeholderText: i18n("e.g. Holiday; Grandma")
            onAccepted: tagDialog.accept()
        }
    }

    AddToAlbumDialog {
        id: addToAlbum
    }

    Kirigami.PromptDialog {
        id: albumRenameDialog
        title: i18n("Rename album")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: { AlbumController.renameAlbum(page.albumId, albumRenameField.text); page.albumName = albumRenameField.text; }
        onOpened: albumRenameField.forceActiveFocus()
        QQC2.TextField {
            id: albumRenameField
            onAccepted: albumRenameDialog.accept()
        }
    }
    Kirigami.PromptDialog {
        id: albumDeleteDialog
        title: i18n("Delete album?")
        subtitle: i18n("“%1” is removed on all devices. The pictures stay unless you also delete them.", page.albumName)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Delete album only")
                icon.name: "edit-delete"
                onTriggered: { AlbumController.deleteAlbum(page.albumId, false); albumDeleteDialog.close(); applicationWindow().pageStack.pop(); }
            },
            Kirigami.Action {
                text: i18n("Delete album and pictures")
                icon.name: "edit-delete"
                onTriggered: { AlbumController.deleteAlbum(page.albumId, true); albumDeleteDialog.close(); applicationWindow().pageStack.pop(); }
            }
        ]
    }
    FolderDialog {
        id: exportFolderDialog
        title: i18n("Export album into a folder")
        onAccepted: AlbumController.exportToFolder(page.albumId, decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, "")))
    }
    FileDialog {
        id: exportZipDialog
        title: i18n("Export album as ZIP file")
        fileMode: FileDialog.SaveFile
        nameFilters: [i18n("ZIP files (*.zip)")]
        defaultSuffix: "zip"
        currentFile: "file://" + page.albumName + ".zip"
        onAccepted: AlbumController.exportToZip(page.albumId, decodeURIComponent(selectedFile.toString().replace(/^file:\/\//, "")))
    }

    CloudDeleteDialog {
        id: cloudDeleteDialog
        onChosen: scope => { NextcloudController.remove(ids, scope); model.clearSelection(); }
    }

    ShareDialog {
        id: shareDialog
    }

    DeleteDialog {
        id: deleteDialog
        onConfirmed: ids => { GalleryController.trash(ids); model.clearSelection(); }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        MediaGrid {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            gridModel: model
            onOpenRequested: gridRow => page.openMedia(model, gridRow)
            onDayFilmRequested: mediaId => dayFilm.play(EasterEggController.dayFilm(mediaId, Settings.excludedFolders))
            onKonami: shakePile.drop(model.allMediaIds())
        }

        TimeJumpScrollbar {
            Layout.fillHeight: true
            Layout.preferredWidth: implicitWidth
            view: grid
            marks: model.jumpMarks
        }
    }

    Kirigami.InlineMessage {
        anchors { top: parent.top; left: parent.left; right: parent.right }
        z: 2
        visible: page.albumId > 0 && page.unavailableEntries > 0
        type: Kirigami.MessageType.Information
        text: i18np("%1 entry of this album is not available on this device.", "%1 entries of this album are not available on this device.", page.unavailableEntries)
        actions: Kirigami.Action {
            text: i18n("Show names")
            onTriggered: applicationWindow().showPassiveNotification(AlbumController.unavailableNames(page.albumId).join(", "), "long")
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: model.mediaCount === 0 && !GalleryController.scanning
        text: page.favoritesOnly ? i18n("No favorites yet") : i18n("No photos or videos found")
        explanation: page.favoritesOnly ? "" : i18n("Add library folders in the settings.")
    }

    QQC2.BusyIndicator {
        anchors.centerIn: parent
        running: GalleryController.scanning && model.mediaCount === 0
        visible: running
    }

    function parseLocation(text: string): var {
        const m = text.trim().match(/^(-?\d+(?:[.,]\d+)?)\s*[,;\s]\s*(-?\d+(?:[.,]\d+)?)$/);
        if (!m) {
            return null;
        }
        const lat = parseFloat(m[1].replace(",", ".")), lon = parseFloat(m[2].replace(",", "."));
        return (Math.abs(lat) <= 90 && Math.abs(lon) <= 180) ? {lat: lat, lon: lon} : null;
    }
    Kirigami.PromptDialog {
        id: locationDialog
        title: i18n("Set location")
        subtitle: i18n("Enter latitude and longitude in decimal degrees, for example 48.7758, 9.1829. The position is also written into the image files.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: {
            const pos = page.parseLocation(locationField.text);
            if (pos) {
                MapController.setLocation(model.selectedIds(), pos.lat, pos.lon);
                model.clearSelection();
            } else {
                applicationWindow().showPassiveNotification(i18n("That is not a valid position."));
            }
        }
        QQC2.TextField {
            id: locationField
            placeholderText: i18n("48.7758, 9.1829")
            onAccepted: locationDialog.accept()
        }
    }
    Connections {
        target: MapController
        function onLocationWritten(written, databaseOnly, failed) {
            applicationWindow().showPassiveNotification(i18n("Location saved: %1 files written, %2 only in the database, %3 failed", written, databaseOnly, failed));
        }
    }

    // Easter eggs (see EasterEggController): triple click on the title, double click on a date header, Konami code
    titleDelegate: Item {
        implicitWidth: titleLabel.implicitWidth
        implicitHeight: titleLabel.implicitHeight
        QQC2.Label {
            id: titleLabel
            anchors.verticalCenter: parent.verticalCenter
            text: page.title
            font.bold: true
        }
        TapHandler {
            enabled: EasterEggController.enabled && !KidsModeController.active
            onTapped: if (tapCount === 3) luckyWheel.open(model.allMediaIds())
        }
    }
    LuckyWheel {
        id: luckyWheel
        z: 100
        onPicked: mediaId => shuffleViewer.begin(model.allMediaIds(), mediaId)
    }
    ShuffleViewer {
        id: shuffleViewer
        z: 101
        onShowInGrid: mediaId => page.showMedia(mediaId)
    }
    DayFilm {
        id: dayFilm
        z: 100
    }
    ShakePile {
        id: shakePile
        z: 100
    }
}
