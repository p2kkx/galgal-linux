import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Folder tree below the library folders. A cleared check box hides the folder (and everything below) from the gallery;
// its favorites and tags are kept.
Kirigami.Page {
    id: page

    signal folderRequested(string path)

    title: i18n("Folder tree")
    padding: 0

    FolderTreeModel {
        id: tree
        roots: Settings.libraryFolders
        excludedFolders: Settings.excludedFolders
        // user changes go to the settings, which rescan and refresh the gallery
        onExcludedFoldersChanged: {
            Settings.excludedFolders = excludedFolders;
            Settings.save();
        }
    }

    Connections {
        target: GalleryController
        function onLibraryChanged() { tree.reload(); }
    }

    TreeView {
        id: view
        anchors.fill: parent
        clip: true
        model: tree
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
        Component.onCompleted: Qt.callLater(() => view.expandRecursively())
        Connections {
            target: tree
            function onModelReset() { Qt.callLater(() => view.expandRecursively()); }
        }

        delegate: Item {
            id: node
            required property TreeView treeView
            required property bool isTreeNode
            required property bool expanded
            required property bool hasChildren
            required property int depth
            required property int row
            required property int column
            required property string name
            required property string path
            required property int count
            required property int checkState
            required property bool isRoot
            required property bool locked

            implicitWidth: view.width
            implicitHeight: Kirigami.Units.gridUnit * 2

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Kirigami.Units.largeSpacing + node.depth * Kirigami.Units.gridUnit * 1.5
                spacing: Kirigami.Units.smallSpacing

                QQC2.ToolButton {
                    icon.name: node.expanded ? "arrow-down" : "arrow-right"
                    display: QQC2.AbstractButton.IconOnly
                    text: node.expanded ? i18n("Collapse") : i18n("Expand")
                    opacity: node.hasChildren ? 1 : 0
                    enabled: node.hasChildren
                    onClicked: node.treeView.toggleExpanded(node.row)
                }
                QQC2.CheckBox {
                    tristate: true
                    enabled: !node.locked // hidden through a parent: include the parent instead
                    checkState: node.checkState
                    // the model decides; a click only asks it to flip
                    nextCheckState: () => node.checkState
                    onClicked: tree.setExcluded(node.treeView.index(node.row, node.column), node.checkState !== Qt.Unchecked)
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: node.isRoot ? node.path : node.name
                    elide: Text.ElideMiddle
                    font.bold: node.isRoot
                    opacity: node.checkState === Qt.Unchecked ? 0.5 : 1
                    TapHandler { onTapped: page.folderRequested(node.path) }
                }
                QQC2.Label {
                    text: node.count
                    opacity: 0.7
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: view.rows === 0
        text: i18n("No library folders")
        explanation: i18n("Add library folders in the settings.")
    }
}
