import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

Kirigami.Page {
    id: page

    title: i18n("Trash")
    padding: 0

    TrashModel {
        id: trashModel
        controller: GalleryController
    }

    Component.onCompleted: GalleryController.reconcileTrash()

    actions: [
        Kirigami.Action {
            text: i18n("Restore")
            icon.name: "edit-undo"
            visible: trashModel.selectedCount > 0
            onTriggered: { GalleryController.restoreFromTrash(trashModel.selectedIds()); trashModel.clearSelection(); }
        },
        Kirigami.Action {
            text: i18n("Delete permanently")
            icon.name: "edit-delete"
            visible: trashModel.selectedCount > 0
            onTriggered: { confirmDelete.ids = trashModel.selectedIds(); confirmDelete.open(); }
        },
        Kirigami.Action {
            text: i18n("Select all")
            icon.name: "edit-select-all"
            enabled: trashModel.count > 0
            onTriggered: trashModel.selectAll()
        },
        Kirigami.Action {
            text: i18n("Empty trash now")
            icon.name: "trash-empty"
            enabled: trashModel.count > 0
            onTriggered: confirmEmpty.open()
        }
    ]

    Shortcut { sequences: ["Escape"]; onActivated: trashModel.clearSelection() }
    Shortcut { sequences: ["Delete"]; enabled: trashModel.selectedCount > 0; onActivated: { confirmDelete.ids = trashModel.selectedIds(); confirmDelete.open(); } }

    Kirigami.PromptDialog {
        id: confirmDelete
        property var ids: []
        title: i18n("Delete permanently?")
        subtitle: i18np("Delete %1 item permanently? This cannot be undone.", "Delete %1 items permanently? This cannot be undone.", ids.length)
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: { GalleryController.deleteFromTrash(ids); trashModel.clearSelection(); }
    }

    Kirigami.PromptDialog {
        id: confirmEmpty
        title: i18n("Empty trash?")
        subtitle: i18n("All items that galgal moved to the trash will be deleted permanently. This cannot be undone.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: GalleryController.emptyTrash()
    }

    GridView {
        id: grid
        anchors.fill: parent
        clip: true
        readonly property real viewWidth: width - scrollBar.width
        cellWidth: Math.max(1, Math.floor(viewWidth / Settings.columnCount))
        cellHeight: cellWidth
        model: trashModel
        QQC2.ScrollBar.vertical: QQC2.ScrollBar { id: scrollBar }

        delegate: Item {
            id: cell
            required property int index
            required property int recordId
            required property string name
            required property bool selected
            required property var stamp

            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                color: Kirigami.Theme.alternateBackgroundColor
                clip: true
                Image {
                    anchors.fill: parent
                    anchors.margins: cell.selected ? parent.width * 0.06 : 0
                    source: "image://trash/" + cell.recordId + "?t=" + cell.stamp
                    asynchronous: true
                    cache: false
                    fillMode: Image.PreserveAspectCrop
                    sourceSize: Qt.size(cell.width * Screen.devicePixelRatio, cell.height * Screen.devicePixelRatio)
                }
                Rectangle {
                    visible: cell.selected
                    anchors.fill: parent
                    color: "transparent"
                    border.width: 3
                    border.color: Kirigami.Theme.highlightColor
                }
            }
            TapHandler {
                onTapped: trashModel.toggle(cell.index)
                onDoubleTapped: { preview.recordId = cell.recordId; preview.open(); }
            }
            QQC2.ToolTip.text: cell.name
            QQC2.ToolTip.visible: hover.hovered
            QQC2.ToolTip.delay: 600
            HoverHandler { id: hover }
        }
    }

    QQC2.Popup {
        id: preview
        property int recordId: 0
        modal: true
        anchors.centerIn: parent
        width: parent.width * 0.85
        height: parent.height * 0.85
        padding: Kirigami.Units.largeSpacing
        ColumnLayout {
            anchors.fill: parent
            Image {
                Layout.fillWidth: true
                Layout.fillHeight: true
                source: preview.recordId ? "image://trash/" + preview.recordId + "?full=1" : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                QQC2.Button {
                    text: i18n("Restore")
                    icon.name: "edit-undo"
                    onClicked: { GalleryController.restoreFromTrash([preview.recordId]); preview.close(); }
                }
                QQC2.Button {
                    text: i18n("Delete permanently")
                    icon.name: "edit-delete"
                    onClicked: { confirmDelete.ids = [preview.recordId]; preview.close(); confirmDelete.open(); }
                }
                QQC2.Button { text: i18n("Close"); onClicked: preview.close() }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        visible: trashModel.count === 0
        text: i18n("The trash is empty")
        icon.name: "user-trash"
    }
}
