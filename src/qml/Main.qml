import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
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

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: false
        modal: root.width < 900
        collapsible: false
        actions: [
            Kirigami.Action {
                text: i18n("Gallery")
                icon.name: "view-list-icons"
                checked: root.currentPage === "gallery"
                onTriggered: root.show("gallery", galleryPage)
            },
            Kirigami.Action {
                text: i18n("Favorites")
                icon.name: "bookmark-new"
                checked: root.currentPage === "favorites"
                onTriggered: root.show("favorites", favoritesPage)
            },
            Kirigami.Action {
                text: i18n("Tags")
                icon.name: "tag"
                checked: root.currentPage === "tags"
                onTriggered: root.show("tags", tagsPage)
            },
            Kirigami.Action {
                text: i18n("Trash")
                icon.name: "user-trash"
                checked: root.currentPage === "trash"
                onTriggered: root.show("trash", trashPage)
            },
            Kirigami.Action {
                text: i18n("Settings")
                icon.name: "configure"
                checked: root.currentPage === "settings"
                onTriggered: root.show("settings", settingsPage)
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

    function openEditor(mediaId: double): void {
        pageStack.push(editorPage, {mediaId: mediaId});
    }

    function openViewer(model, row: int): void {
        pageStack.push(viewerPage, {gridModel: model, startRow: row});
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
        id: editorPage
        EditorPage {
            onCloseRequested: root.pageStack.pop()
        }
    }

    Component {
        id: viewerPage
        ViewerPage {
            onEditRequested: mediaId => root.openEditor(mediaId)
            onCloseRequested: {
                if (root.visibility === Window.FullScreen) {
                    root.visibility = Window.AutomaticVisibility;
                }
                root.pageStack.pop();
            }
        }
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
    Component.onCompleted: pageStack.push(galleryPage)
}
