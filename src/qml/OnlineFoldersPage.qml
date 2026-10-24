import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// The Nextcloud folder tree. The check box puts a folder (with its subfolders) into the gallery; "Open" shows it.
Kirigami.Page {
    id: page

    signal folderRequested(string path)
    signal settingsRequested

    title: i18n("Online folders")
    padding: 0

    property var selected: NextcloudController.selectedFolders()

    ListModel { id: nodes }

    function indexOfPath(path: string): int {
        for (let i = 0; i < nodes.count; ++i) {
            if (nodes.get(i).path === path) {
                return i;
            }
        }
        return -1;
    }
    function expand(i: int): void {
        const n = nodes.get(i);
        if (n.expanded || n.loading) {
            return;
        }
        nodes.setProperty(i, "loading", true);
        NextcloudController.listFolder(n.path);
    }
    function collapse(i: int): void {
        const depth = nodes.get(i).depth;
        while (i + 1 < nodes.count && nodes.get(i + 1).depth > depth) {
            nodes.remove(i + 1);
        }
        nodes.setProperty(i, "expanded", false);
    }
    function setSelected(path: string, on: bool): void {
        const list = selected.filter(p => p !== path);
        if (on) {
            list.push(path);
        }
        selected = list;
        NextcloudController.setSelectedFolders(list);
        for (let i = 0; i < nodes.count; ++i) {
            nodes.setProperty(i, "selected", list.includes(nodes.get(i).path));
        }
    }

    Component.onCompleted: {
        nodes.append({path: "/", name: i18n("All files"), depth: 0, expanded: false, loading: false, selected: selected.includes("/")});
        if (NextcloudController.connected) {
            expand(0);
        }
    }

    Connections {
        target: NextcloudController
        function onFolderListed(dir, entries, ok, error) {
            const i = page.indexOfPath(dir);
            if (i < 0) {
                return;
            }
            nodes.setProperty(i, "loading", false);
            if (!ok) {
                applicationWindow().showPassiveNotification(error);
                return;
            }
            const depth = nodes.get(i).depth + 1;
            let at = i + 1;
            for (const e of entries) {
                if (e.isDir) {
                    nodes.insert(at++, {path: e.path, name: e.name, depth: depth, expanded: false, loading: false, selected: page.selected.includes(e.path)});
                }
            }
            nodes.setProperty(i, "expanded", true);
        }
        function onStateChanged() {
            if (NextcloudController.connected && nodes.count === 1 && !nodes.get(0).expanded) {
                page.expand(0);
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: NextcloudController.state !== 1
            type: NextcloudController.state === 0 ? Kirigami.MessageType.Information : Kirigami.MessageType.Warning
            text: NextcloudController.status
            actions: Kirigami.Action {
                text: i18n("Open settings")
                icon.name: "configure"
                onTriggered: page.settingsRequested()
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: nodes
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

            delegate: Item {
                id: row
                required property int index
                required property string path
                required property string name
                required property int depth
                required property bool expanded
                required property bool loading
                required property bool selected

                width: ListView.view.width
                height: Kirigami.Units.gridUnit * 2

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Kirigami.Units.largeSpacing + row.depth * Kirigami.Units.gridUnit * 1.5
                    spacing: Kirigami.Units.smallSpacing

                    QQC2.ToolButton {
                        icon.name: row.expanded ? "arrow-down" : "arrow-right"
                        display: QQC2.AbstractButton.IconOnly
                        text: row.expanded ? i18n("Collapse") : i18n("Expand")
                        enabled: NextcloudController.connected && !row.loading
                        onClicked: row.expanded ? page.collapse(row.index) : page.expand(row.index)
                    }
                    QQC2.CheckBox {
                        checked: row.selected
                        onToggled: page.setSelected(row.path, checked)
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.name
                        elide: Text.ElideMiddle
                    }
                    QQC2.BusyIndicator {
                        visible: row.loading
                        running: visible
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 1.5
                        Layout.preferredWidth: Layout.preferredHeight
                    }
                    QQC2.Button {
                        text: i18n("Open")
                        enabled: row.selected
                        QQC2.ToolTip.text: i18n("Select the folder to show it in the gallery")
                        QQC2.ToolTip.visible: hovered && !row.selected
                        onClicked: page.folderRequested(row.path)
                    }
                }
            }
        }
    }
}
