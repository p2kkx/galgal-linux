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
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar

    signal closeRequested
    signal editRequested(double mediaId)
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
            enabled: viewer.mediaId !== 0 && !viewer.isVideo && viewer.source !== 1 // editing pure cloud pictures comes later
            onTriggered: page.editRequested(viewer.mediaId)
        },
        Kirigami.Action {
            text: i18n("Delete")
            icon.name: "edit-delete"
            shortcut: "Delete"
            enabled: viewer.mediaId !== 0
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
    Shortcut { sequences: ["Right", "PgDown", "Space"]; enabled: page.isCurrentPage; onActivated: viewer.next() }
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
                animated: viewer.isAnimated
                source: viewer.mediaId === 0 ? "" : viewer.isAnimated ? "file://" + viewer.path
                        : (viewer.isVideo ? "image://thumb/" + viewer.mediaId : "image://viewer/" + viewer.mediaId + "?o=" + viewer.version + "&m=" + viewer.stamp)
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

            QQC2.Label {
                visible: viewer.isVideo
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Kirigami.Units.gridUnit * 2
                text: i18n("Playback is coming in a later version")
                color: "white"
                padding: Kirigami.Units.largeSpacing
                background: Rectangle { color: "#99000000"; radius: Kirigami.Units.smallSpacing }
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
}
