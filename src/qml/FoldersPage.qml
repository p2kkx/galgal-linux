import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Folders that hold media, as tiles with a cover or as a list. Click opens the folder in the gallery.
Kirigami.Page {
    id: page

    signal folderRequested(string path)

    title: i18n("Folders")
    padding: 0

    FolderListModel {
        id: folders
        excludedFolders: Settings.excludedFolders
        Component.onCompleted: reload()
    }

    Connections {
        target: GalleryController
        function onLibraryChanged() { folders.reload(); }
    }

    actions: [
        Kirigami.Action {
            text: Settings.folderViewTiles ? i18n("Show as list") : i18n("Show as tiles")
            icon.name: Settings.folderViewTiles ? "view-list-details" : "view-list-icons"
            onTriggered: { Settings.folderViewTiles = !Settings.folderViewTiles; Settings.save(); }
        }
    ]

    GridView {
        id: tiles
        anchors.fill: parent
        visible: Settings.folderViewTiles
        clip: true
        model: folders
        readonly property real tile: Kirigami.Units.gridUnit * 10
        cellWidth: Math.floor(width / Math.max(1, Math.floor(width / tile)))
        cellHeight: cellWidth
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        delegate: Item {
            id: cell
            required property string name
            required property string path
            required property int count
            required property double coverMediaId
            width: tiles.cellWidth
            height: tiles.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.smallSpacing
                color: Kirigami.Theme.alternateBackgroundColor
                radius: Kirigami.Units.smallSpacing
                clip: true

                Image {
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize: Qt.size(width, height)
                    source: cell.coverMediaId > 0 ? "image://thumb/" + cell.coverMediaId : ""
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: label.implicitHeight + Kirigami.Units.smallSpacing * 2
                    color: "#b0000000"
                    QQC2.Label {
                        id: label
                        anchors.fill: parent
                        anchors.margins: Kirigami.Units.smallSpacing
                        text: cell.name + " (" + cell.count + ")"
                        color: "white"
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.folderRequested(cell.path)
                }
            }
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        visible: !Settings.folderViewTiles
        clip: true
        model: folders
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        delegate: QQC2.ItemDelegate {
            id: row
            required property string name
            required property string path
            required property int count
            required property double coverMediaId
            width: list.width
            onClicked: page.folderRequested(row.path)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Image {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize: Qt.size(width, height)
                    source: row.coverMediaId > 0 ? "image://thumb/" + row.coverMediaId : ""
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label { text: row.name; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
                    QQC2.Label { text: row.path; elide: Text.ElideMiddle; Layout.fillWidth: true; opacity: 0.7; font: Kirigami.Theme.smallFont }
                }
                QQC2.Label { text: i18np("%1 item", "%1 items", row.count) }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: tiles.count === 0
        text: i18n("No folders with photos or videos")
    }
}
