import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

Kirigami.Page {
    id: page

    property var gridModel
    property int startRow: -1
    property bool showDetails: false
    property var info: ({})

    title: viewer.name
    padding: 0
    globalToolBarStyle: KidsModeController.active ? Kirigami.ApplicationHeaderStyle.None : Kirigami.ApplicationHeaderStyle.ToolBar

    signal closeRequested
    signal editRequested(double mediaId)
    signal editVideoRequested(double mediaId)
    signal showInGalleryRequested(double mediaId)

    ViewerController {
        id: viewer
        gridModel: page.gridModel
        gallery: GalleryController
        Component.onCompleted: currentRow = page.startRow
        onCurrentChanged: if (page.showDetails) page.info = viewer.details()
        onCloseRequested: page.closeRequested()
        onMessage: text => applicationWindow().showPassiveNotification(text)
    }

    onShowDetailsChanged: info = showDetails ? viewer.details() : ({})

    actions: [
        Kirigami.Action {
            text: i18n("Favorite")
            icon.name: viewer.favorite ? "starred-symbolic" : "non-starred-symbolic"
            shortcut: "F"
            onTriggered: viewer.toggleFavorite()
        },
        Kirigami.Action {
            text: i18n("Rotate left")
            icon.name: "object-rotate-left"
            shortcut: "Ctrl+L"
            enabled: !viewer.isVideo
            onTriggered: viewer.source === 1 ? NextcloudController.rotate(viewer.mediaId, false) : viewer.rotate(false)
        },
        Kirigami.Action {
            text: i18n("Rotate right")
            icon.name: "object-rotate-right"
            shortcut: "Ctrl+R"
            enabled: !viewer.isVideo
            onTriggered: viewer.source === 1 ? NextcloudController.rotate(viewer.mediaId, true) : viewer.rotate(true)
        },
        Kirigami.Action {
            text: i18n("Share…")
            icon.name: "emblem-shared-symbolic"
            enabled: viewer.mediaId !== 0
            visible: ShareController.available
            onTriggered: shareDialog.shareIds([viewer.mediaId])
        },
        Kirigami.Action {
            text: i18n("Add to album")
            icon.name: "bookmark-new"
            enabled: viewer.mediaId !== 0
            onTriggered: { addToAlbum.ids = [viewer.mediaId]; addToAlbum.open(); }
        },
        Kirigami.Action {
            text: i18n("Show in gallery")
            icon.name: "go-jump"
            shortcut: "Ctrl+G"
            enabled: viewer.mediaId !== 0
            onTriggered: page.showInGalleryRequested(viewer.mediaId)
        },
        Kirigami.Action {
            text: i18n("Edit")
            icon.name: "document-edit"
            shortcut: "Ctrl+E"
            enabled: viewer.mediaId !== 0 && viewer.source !== 1 // editing pure cloud pictures and videos: save locally first
            onTriggered: viewer.isVideo ? page.editVideoRequested(viewer.mediaId) : page.editRequested(viewer.mediaId)
        },
        Kirigami.Action {
            text: i18n("Delete")
            icon.name: "edit-delete"
            shortcut: "Delete"
            enabled: viewer.mediaId !== 0 && !KidsModeController.active
            onTriggered: viewer.source !== 0 ? cloudDelete.open() : deleteDialog.open()
        },
        Kirigami.Action {
            text: i18n("Save locally")
            icon.name: "folder-download"
            visible: viewer.source === 1
            onTriggered: NextcloudController.saveLocally([viewer.mediaId])
        },
        Kirigami.Action {
            text: i18n("Tags")
            icon.name: "tag"
            shortcut: "T"
            enabled: viewer.mediaId !== 0
            onTriggered: {
                page.showDetails = true;
                details.focusTags();
            }
        },
        Kirigami.Action {
            text: i18n("Details")
            icon.name: "documentinfo"
            shortcut: "I"
            checkable: true
            checked: page.showDetails
            onTriggered: page.showDetails = !page.showDetails
        },
        Kirigami.Action {
            text: i18n("Fullscreen")
            icon.name: "view-fullscreen"
            shortcut: "F11"
            onTriggered: {
                const w = applicationWindow();
                w.visibility = w.visibility === Window.FullScreen ? Window.AutomaticVisibility : Window.FullScreen;
            }
        }
    ]

    // the editor lies on top of the viewer and uses Escape itself
    Shortcut { sequences: ["Left", "PgUp"]; enabled: page.isCurrentPage; onActivated: viewer.previous() }
    Shortcut { sequences: ["Right", "PgDown"]; enabled: page.isCurrentPage; onActivated: viewer.next() }
    Shortcut { sequences: ["Space"]; enabled: page.isCurrentPage && !viewer.isVideo; onActivated: viewer.next() }
    // videos: Space plays and pauses, Shift+arrows seek by five seconds, S switches double speed
    Shortcut { sequences: ["Space"]; enabled: page.isCurrentPage && viewer.isVideo; onActivated: videoPlayer.toggle() }
    Shortcut { sequences: ["Shift+Left"]; enabled: page.isCurrentPage && viewer.isVideo; onActivated: videoPlayer.seekBy(-VideoController.kSeekStepMs) }
    Shortcut { sequences: ["Shift+Right"]; enabled: page.isCurrentPage && viewer.isVideo; onActivated: videoPlayer.seekBy(VideoController.kSeekStepMs) }
    Shortcut { sequences: ["S"]; enabled: page.isCurrentPage && viewer.isVideo; onActivated: videoPlayer.fast = !videoPlayer.fast }
    Shortcut { sequences: ["Escape"]; enabled: page.isCurrentPage; onActivated: page.closeRequested() }

    AddToAlbumDialog {
        id: addToAlbum
    }

    CloudDeleteDialog {
        id: cloudDelete
        ids: [viewer.mediaId]
        kind: viewer.source === 2 ? 2 : 1
        onChosen: scope => NextcloudController.remove([viewer.mediaId], scope)
    }

    DeleteDialog {
        id: deleteDialog
        ids: [viewer.mediaId]
        onConfirmed: viewer.trashCurrent()
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "black"

            ZoomableImage {
                id: image
                anchors.fill: parent
                visible: !viewer.isVideo
                animated: viewer.isAnimated
                source: viewer.mediaId === 0 || viewer.isVideo ? "" : viewer.isAnimated ? "file://" + viewer.path
                        : "image://viewer/" + viewer.mediaId + "?o=" + viewer.version + "&m=" + viewer.stamp
                onNavigate: step => step > 0 ? viewer.next() : viewer.previous()
            }

            // neighbours are decoded in the background so paging feels instant
            Image {
                visible: false
                asynchronous: true
                cache: true
                source: viewer.hasNext && !viewer.isVideo ? "image://viewer/" + viewer.nextId : ""
                sourceSize: Qt.size(image.width * Screen.devicePixelRatio, image.height * Screen.devicePixelRatio)
            }
            Image {
                visible: false
                asynchronous: true
                cache: true
                source: viewer.hasPrevious && !viewer.isVideo ? "image://viewer/" + viewer.previousId : ""
                sourceSize: Qt.size(image.width * Screen.devicePixelRatio, image.height * Screen.devicePixelRatio)
            }

            VideoPlayer {
                id: videoPlayer
                anchors.fill: parent
                visible: viewer.isVideo
                source: viewer.isVideo ? VideoController.sourceFor(viewer.mediaId) : ""
            }
        }

        Kirigami.Separator { visible: page.showDetails; Layout.fillHeight: true }

        DetailsPanel {
            id: details
            mediaId: viewer.mediaId
            visible: page.showDetails
            Layout.fillHeight: true
            info: page.info
        }
    }

    ShareDialog {
        id: shareDialog
    }
}
