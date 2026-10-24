import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Albums as circles with a cover picture. Click opens the album, right click renames or deletes it.
Kirigami.Page {
    id: page

    signal albumRequested(double albumId, string name)

    title: i18n("Albums")
    padding: 0

    property double menuAlbum: 0
    property string menuName: ""

    AlbumModel {
        id: albums
        Component.onCompleted: reload()
    }
    Connections {
        target: AlbumController
        function onAlbumsChanged() { albums.reload(); }
    }
    Connections {
        target: GalleryController
        function onLibraryChanged() { albums.reload(); }
    }

    actions: [
        Kirigami.Action {
            text: i18n("New album")
            icon.name: "list-add"
            onTriggered: { newField.text = ""; newDialog.open(); }
        },
        Kirigami.Action {
            text: i18n("Sync now")
            icon.name: "view-refresh"
            enabled: AlbumController.syncState !== 0
            onTriggered: AlbumController.syncNow()
        }
    ]

    Kirigami.PromptDialog {
        id: newDialog
        title: i18n("New album")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: AlbumController.createAlbum(newField.text)
        onOpened: newField.forceActiveFocus()
        QQC2.TextField {
            id: newField
            placeholderText: i18n("Album name")
            onAccepted: newDialog.accept()
        }
    }
    Kirigami.PromptDialog {
        id: renameDialog
        title: i18n("Rename album")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: AlbumController.renameAlbum(page.menuAlbum, renameField.text)
        onOpened: renameField.forceActiveFocus()
        QQC2.TextField {
            id: renameField
            onAccepted: renameDialog.accept()
        }
    }
    Kirigami.PromptDialog {
        id: deleteDialog
        title: i18n("Delete album?")
        subtitle: i18n("“%1” is removed on all devices. The pictures stay unless you also delete them.", page.menuName)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Delete album only")
                icon.name: "edit-delete"
                onTriggered: { AlbumController.deleteAlbum(page.menuAlbum, false); deleteDialog.close(); }
            },
            Kirigami.Action {
                text: i18n("Delete album and pictures")
                icon.name: "edit-delete"
                onTriggered: { AlbumController.deleteAlbum(page.menuAlbum, true); deleteDialog.close(); }
            }
        ]
    }
    QQC2.Menu {
        id: albumMenu
        QQC2.MenuItem {
            text: i18n("Rename…")
            icon.name: "edit-rename"
            onTriggered: { renameField.text = page.menuName; renameDialog.open(); }
        }
        QQC2.MenuItem {
            text: i18n("Delete…")
            icon.name: "edit-delete"
            onTriggered: deleteDialog.open()
        }
    }

    GridView {
        id: grid
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        clip: true
        model: albums
        readonly property real circle: Kirigami.Units.gridUnit * 8
        cellWidth: Math.floor(width / Math.max(1, Math.floor(width / (circle + Kirigami.Units.largeSpacing * 2))))
        cellHeight: circle + Kirigami.Units.gridUnit * 3
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        delegate: Item {
            id: cell
            required property double albumId
            required property string name
            required property int count
            required property double coverMediaId
            width: grid.cellWidth
            height: grid.cellHeight

            ColumnLayout {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Kirigami.Units.smallSpacing

                Item {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: grid.circle
                    Layout.preferredHeight: grid.circle

                    Rectangle {
                        id: circleMask
                        anchors.fill: parent
                        radius: width / 2
                        visible: false
                        layer.enabled: true
                    }
                    Item {
                        id: content
                        anchors.fill: parent
                        visible: false
                        layer.enabled: true
                        Rectangle { anchors.fill: parent; color: Kirigami.Theme.alternateBackgroundColor }
                        Image {
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            sourceSize: Qt.size(grid.circle, grid.circle)
                            source: cell.coverMediaId > 0 ? "image://thumb/" + cell.coverMediaId : ""
                        }
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: content
                        maskEnabled: true
                        maskSource: circleMask
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                page.menuAlbum = cell.albumId;
                                page.menuName = cell.name;
                                albumMenu.popup();
                            } else {
                                page.albumRequested(cell.albumId, cell.name);
                            }
                        }
                    }
                }
                QQC2.Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: grid.circle
                    text: cell.name
                    font.bold: true
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                }
                QQC2.Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: i18np("%1 item", "%1 items", cell.count)
                    opacity: 0.7
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: grid.count === 0
        text: i18n("No albums yet")
        explanation: i18n("Select pictures in the gallery and add them to an album.")
    }

    footer: QQC2.ToolBar {
        visible: AlbumController.syncState === 3 || AlbumController.syncState === 4 || AlbumController.syncState === 5
        contentItem: QQC2.Label { text: AlbumController.syncStatus; wrapMode: Text.Wrap }
    }
}
