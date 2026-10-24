import QtQuick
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
    readonly property alias gridModel: model
    // Flat grid row of the clicked medium; the main window opens the viewer.
    signal openMedia(var gridModel, int gridRow)

    title: tag !== "" ? i18n("Tag: %1", tag) : folder !== "" ? folder.split("/").pop() : favoritesOnly ? i18n("Favorites") : i18n("Gallery")
    padding: 0

    MediaGridModel {
        id: model
        sortMode: Settings.sortMode
        favoritesOnly: page.favoritesOnly
        tag: page.tag
        minConfidence: page.minConfidence
        folder: page.folder
        excludedFolders: Settings.excludedFolders
        Component.onCompleted: reload()
    }

    header: QQC2.ToolBar {
        visible: page.tag !== "" || page.folder !== ""
        contentItem: RowLayout {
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

    Connections {
        target: GalleryController
        function onLibraryChanged() { model.reload(); }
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
            text: i18n("Tags…")
            icon.name: "tag"
            visible: model.selectedCount > 0
            shortcut: "T"
            onTriggered: { tagField.text = ""; tagDialog.open(); tagField.forceActiveFocus(); }
        },
        Kirigami.Action {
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

    CloudDeleteDialog {
        id: cloudDeleteDialog
        onChosen: scope => { NextcloudController.remove(ids, scope); model.clearSelection(); }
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
        }

        TimeJumpScrollbar {
            Layout.fillHeight: true
            Layout.preferredWidth: implicitWidth
            view: grid
            marks: model.jumpMarks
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
}
