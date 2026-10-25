import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import QtQuick.Window
import org.galgal.linux

Kirigami.ApplicationWindow {
    id: root

    title: i18n("galgal")
    width: Kirigami.Units.gridUnit * 60
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 20

    property string currentPage: "gallery"

    function show(page: string, component: var): void {
        if (currentPage === page) {
            return;
        }
        currentPage = page;
        pageStack.clear();
        pageStack.push(component);
    }

    // kids mode: fullscreen, no menu, nothing to press (the controllers refuse changes as well)
    visibility: KidsModeController.active ? Window.FullScreen : Window.Windowed
    Shortcut {
        sequence: "Ctrl+Alt+K"
        onActivated: KidsModeController.requestExit()
    }
    Connections {
        target: KidsModeController
        function onExitConfirmationRequested() { kidsExitDialog.open(); }
        function onActiveChanged() {
            root.currentPage = "";
            root.show("gallery", galleryPage);
        }
    }
    Kirigami.PromptDialog {
        id: kidsExitDialog
        title: i18n("Leave kids mode?")
        subtitle: i18n("Everything is available again after this.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: KidsModeController.confirmExit()
    }

    // The side bar: big icons, rounded selection. `key` is the page name used by root.show(); `run` opens it.
    readonly property var navItems: [
        {key: "gallery", text: i18n("Gallery"), icon: "view-list-icons"},
        {key: "camera", text: i18n("Camera folder"), icon: "camera-photo"},
        {key: "favorites", text: i18n("Favorites"), icon: "bookmark-new"},
        {key: "videos", text: i18n("Videos"), icon: "video-x-generic"},
        {key: "albums", text: i18n("Albums"), icon: "view-media-album-cover"},
        {key: "map", text: i18n("Map"), icon: "map-globe"},
        {key: "search", text: i18n("Search"), icon: "edit-find"},
        {key: "people", text: i18n("People"), icon: "im-user"},
        {key: "online", text: i18n("Online folders"), icon: "folder-cloud"},
        {key: "folders", text: i18n("Folders"), icon: "folder"},
        {key: "foldertree", text: i18n("Folder tree"), icon: "view-list-tree"},
        {key: "tags", text: i18n("Tags"), icon: "tag"},
        {key: "trash", text: i18n("Trash"), icon: "user-trash"}
    ]
    readonly property var navItemsBottom: [
        {key: "duplicates", text: i18n("Find duplicates"), icon: "edit-copy"},
        {key: "backup", text: i18n("Backup"), icon: "folder-sync"},
        {key: "kids", text: i18n("Kids mode"), icon: "face-smile", visible: KidsModeController.enabled},
        {key: "settings", text: i18n("Settings"), icon: "configure"}
    ]
    function navigate(key: string): void {
        switch (key) {
        case "gallery": show("gallery", galleryPage); break;
        case "camera": show("camera", Settings.cameraFolder !== "" ? cameraPage : cameraMissingPage); break;
        case "favorites": show("favorites", favoritesPage); break;
        case "videos": show("videos", videosPage); break;
        case "albums": show("albums", albumsPage); break;
        case "map": show("map", mapPage); break;
        case "search": show("search", searchPage); break;
        case "people": show("people", personsPage); break;
        case "online": show("online", onlineFoldersPage); break;
        case "folders": show("folders", foldersPage); break;
        case "foldertree": show("foldertree", folderTreePage); break;
        case "tags": show("tags", tagsPage); break;
        case "trash": show("trash", trashPage); break;
        case "duplicates": show("duplicates", duplicatesPage); break;
        case "backup": show("backup", backupPage); break;
        case "kids": KidsModeController.enter(); break;
        case "settings": show("settings", settingsPage); break;
        }
    }

    // the chosen look reaches the pages, the side bar and the dialogs through the Kirigami theme
    ThemeApplier { target: root.contentItem }
    ThemeApplier { target: root.pageStack }
    ThemeApplier { target: sideBar }

    globalDrawer: Kirigami.GlobalDrawer {
        enabled: !KidsModeController.active
        drawerOpen: KidsModeController.active ? false : drawerOpen
        isMenu: false
        modal: root.width < 900
        collapsible: false
        width: Kirigami.Units.gridUnit * 15
        actions: []
        topContent: [
            ColumnLayout {
                id: sideBar
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.navItems
                    delegate: NavButton {
                        required property var modelData
                        text: modelData.text
                        iconName: modelData.icon
                        selected: root.currentPage === modelData.key
                        onClicked: root.navigate(modelData.key)
                    }
                }
                Kirigami.Separator { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.smallSpacing; Layout.bottomMargin: Kirigami.Units.smallSpacing }
                Repeater {
                    model: root.navItemsBottom
                    delegate: NavButton {
                        required property var modelData
                        visible: modelData.visible ?? true
                        text: modelData.text
                        iconName: modelData.icon
                        selected: root.currentPage === modelData.key
                        onClicked: root.navigate(modelData.key)
                    }
                }
            }
        ]
    }

    Component {
        id: placeholderPage
        Kirigami.Page {
            title: i18n("galgal")
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                text: i18n("Nothing here yet")
            }
        }
    }

    // "Open with galgal": a known picture opens in its folder, an unknown one alone
    MediaGridModel {
        id: externalModel
        sortMode: Settings.sortMode
        excludedFolders: []
    }
    property double externalWanted: 0
    function openExternal(path: string): void {
        const r = OpenFileController.open(path);
        if (r.error !== "") {
            showPassiveNotification(r.error);
            return;
        }
        externalWanted = r.mediaId;
        externalModel.folder = r.known ? r.folder : "";
        externalModel.onlyId = r.known ? 0 : r.mediaId;
        externalModel.reload();
        if (externalModel.rowForMedia(r.mediaId) >= 0) {
            finishExternal();
        } // otherwise onReloaded continues
    }
    function finishExternal(): void {
        const row = externalModel.rowForMedia(externalWanted);
        if (externalWanted !== 0 && row >= 0) {
            externalWanted = 0;
            root.raise();
            root.requestActivate();
            pageStack.push(viewerPage, {gridModel: externalModel, startRow: row});
        }
    }
    Connections {
        target: externalModel
        function onReloaded() { if (root.externalWanted !== 0) root.finishExternal(); }
    }
    Connections {
        target: OpenFileController
        function onOpenRequested(paths) {
            if (paths.length > 0) {
                root.openExternal(paths[0]);
            } else {
                root.raise();
                root.requestActivate();
            }
        }
    }

    function openEditor(mediaId: double): void {
        pageStack.push(editorPage, {mediaId: mediaId});
    }

    function openViewer(model, row: int): void {
        pageStack.push(viewerPage, {gridModel: model, startRow: row});
    }

    Component {
        id: backupPage
        BackupPage {}
    }

    Component {
        id: duplicatesPage
        DuplicatesPage {}
    }

    Component {
        id: mapPage
        MapPage {
            onAreaRequested: (south, west, north, east) => root.pageStack.push(galleryPage, {bounds: {south: south, west: west, north: north, east: east}})
        }
    }

    Component {
        id: searchPage
        GalleryPage {
            searchMode: true
            onOpenMedia: (model, row) => root.openViewer(model, row)
        }
    }

    Component {
        id: personsPage
        PersonsPage {
            onPersonRequested: (personId, name) => root.pageStack.push(galleryPage, {personId: personId, personName: name})
            onLogRequested: root.pageStack.push(logPage)
        }
    }

    Component {
        id: logPage
        LogPage {}
    }

    Component {
        id: galleryPage
        GalleryPage {
            onOpenMedia: (model, row) => root.openViewer(model, row)
        }
    }

    Component {
        id: favoritesPage
        FavoritesPage {
            onOpenMedia: (model, row) => root.openViewer(model, row)
        }
    }

    Component {
        id: videoEditorPage
        VideoEditorPage {
            onCloseRequested: root.pageStack.pop()
        }
    }

    Component {
        id: editorPage
        EditorPage {
            onCloseRequested: root.pageStack.pop()
        }
    }

    Component {
        id: viewerPage
        ViewerPage {
            onEditRequested: mediaId => root.openEditor(mediaId)
            onEditVideoRequested: mediaId => root.pageStack.push(videoEditorPage, {mediaId: mediaId})
            onShowInGalleryRequested: mediaId => root.showInGallery(mediaId)
            onCloseRequested: {
                if (root.visibility === Window.FullScreen) {
                    root.visibility = Window.AutomaticVisibility;
                }
                root.pageStack.pop();
            }
        }
    }

    Component {
        id: cameraPage
        GalleryPage {
            folder: Settings.cameraFolder
            onOpenMedia: (model, row) => root.openViewer(model, row)
        }
    }

    Component {
        id: cameraMissingPage
        Kirigami.Page {
            title: i18n("Camera folder")
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                text: i18n("No camera folder chosen")
                explanation: i18n("galgal looks for a folder named DCIM or Camera. You can pick one in the settings.")
                helpfulAction: Kirigami.Action {
                    text: i18n("Open settings")
                    icon.name: "configure"
                    onTriggered: root.show("settings", settingsPage)
                }
            }
        }
    }

    Component {
        id: videosPage
        GalleryPage {
            mediaType: 1
            onOpenMedia: (model, row) => root.openViewer(model, row)
        }
    }

    Component {
        id: albumsPage
        AlbumsPage {
            onAlbumRequested: (albumId, name) => root.pageStack.push(galleryPage, {albumId: albumId, albumName: name})
        }
    }

    LocalOnlyDialog {
        id: localOnlyDialog
    }
    DeleteDialog {
        id: albumFilesDialog
        onConfirmed: ids => GalleryController.trash(ids)
    }
    CloudDeleteDialog {
        id: albumCloudFilesDialog
        onChosen: scope => NextcloudController.remove(ids, scope)
    }
    Connections {
        target: AlbumController
        function onLocalOnlyDecisionNeeded(albumId, ids) {
            localOnlyDialog.albumId = albumId;
            localOnlyDialog.ids = ids;
            localOnlyDialog.open();
        }
        function onDeleteFilesRequested(ids) {
            const kind = NextcloudController.cloudKind(ids);
            if (kind > 0) {
                albumCloudFilesDialog.ids = ids;
                albumCloudFilesDialog.kind = kind;
                albumCloudFilesDialog.open();
            } else {
                albumFilesDialog.ids = ids;
                albumFilesDialog.open();
            }
        }
        function onMessage(text) { root.showPassiveNotification(text); }
        function onExportFinished(ok, text) { root.showPassiveNotification(text, "long"); }
    }

    Component {
        id: onlineFoldersPage
        OnlineFoldersPage {
            onFolderRequested: path => root.pageStack.push(galleryPage, {folder: path === "/" ? "nextcloud:" : "nextcloud:" + path})
            onSettingsRequested: root.show("settings", settingsPage)
        }
    }

    Connections {
        target: VideoController
        function onMessage(text) { root.showPassiveNotification(text); }
    }

    Connections {
        target: NextcloudController
        function onOperationFinished(ok, message) {
            if (message !== "") {
                root.showPassiveNotification(message);
            }
        }
    }

    Component {
        id: foldersPage
        FoldersPage {
            onFolderRequested: path => root.pageStack.push(galleryPage, {folder: path})
        }
    }

    Component {
        id: folderTreePage
        FolderTreePage {
            onFolderRequested: path => root.pageStack.push(galleryPage, {folder: path})
        }
    }

    // Closes viewer and filters, shows the medium in the plain gallery.
    function showInGallery(mediaId: double): void {
        currentPage = "gallery";
        pageStack.clear();
        const page = pageStack.push(galleryPage);
        page.showMedia(mediaId);
    }

    Component {
        id: tagsPage
        TagsPage {
            onTagRequested: name => root.pageStack.push(galleryPage, {tag: name})
        }
    }

    Component {
        id: trashPage
        TrashPage {}
    }

    DeleteDialog {
        id: permanentDialog
        permanent: true
        onConfirmed: ids => GalleryController.deleteFilesPermanently(ids)
    }

    Connections {
        target: GalleryController
        function onPermanentDeleteRequested(ids) {
            permanentDialog.ids = ids;
            permanentDialog.open();
        }
    }

    Component {
        id: settingsPage
        SettingsPage {}
    }

    footer: QQC2.ToolBar {
        visible: TagController.queuePending > 0 || TagController.queueParked > 0
        contentItem: QQC2.Label {
            text: TagController.queuePending > 0
                ? i18n("Writing tags to files … %1 open", TagController.queuePending)
                : i18np("%1 file is not writable, its tags are only stored in galgal", "%1 files are not writable, their tags are only stored in galgal", TagController.queueParked)
        }
    }

    pageStack.columnView.columnResizeMode: Kirigami.ColumnView.SingleColumn
    // the modern looks colour the toolbar like the page (the "Header" colour set would bring back the desktop colours)
    pageStack.globalToolBar.colorSet: DesignController.custom ? Kirigami.Theme.Window : Kirigami.Theme.Header
    Component.onCompleted: {
        pageStack.push(galleryPage);
        if (OpenFileController.startupFiles.length > 0) {
            Qt.callLater(() => root.openExternal(OpenFileController.startupFiles[0]));
        }
    }
}
