import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Virtualised grid: a ListView over layout rows (full-width section headers and rows of tiles).
ListView {
    id: list

    required property MediaGridModel gridModel
    readonly property int columns: Settings.columnCount
    readonly property real viewWidth: width - scrollBar.width
    readonly property real cell: Math.floor(viewWidth / columns)
    property alias rowsModel: rows

    signal openRequested(int gridRow)
    signal dayFilmRequested(double mediaId)
    signal konami()

    Keys.onPressed: event => {
        if (EasterEggController.feedKey(event.key)) {
            konami();
        }
        event.accepted = false;
    }

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    reuseItems: true
    cacheBuffer: Math.max(0, cell * 3)
    QQC2.ScrollBar.vertical: QQC2.ScrollBar { id: scrollBar }

    model: GridRowsModel {
        id: rows
        source: list.gridModel
        columns: list.columns
    }

    function scrollToGridRow(gridRow: int): void {
        list.positionViewAtIndex(rows.layoutRowForGridRow(gridRow), ListView.Contain);
    }

    function tileClicked(gridRow: int, modifiers: int): void {
        const multi = modifiers & (Qt.ControlModifier | Qt.ShiftModifier);
        if (multi) {
            gridModel.select(gridRow, modifiers);
        } else if (gridModel.selectedCount > 0) {
            gridModel.select(gridRow, Qt.ControlModifier);
        } else {
            openRequested(gridRow);
        }
    }

    // Keep the viewed position when the model is reset (e.g. after a rescan changed something).
    property real savedY: 0
    Connections {
        target: rows
        function onModelAboutToBeReset() { list.savedY = list.contentY; }
        function onModelReset() { Qt.callLater(() => list.contentY = Math.min(list.savedY, Math.max(0, list.contentHeight - list.height))); }
    }

    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: event => {
            const step = event.angleDelta.y > 0 ? -1 : 1;
            Settings.columnCount = Math.max(2, Math.min(12, Settings.columnCount + step));
            Settings.save();
        }
    }

    delegate: Item {
        id: row

        required property int index
        required property bool isHeader
        required property string label
        required property bool collapsed
        required property int sectionCount
        required property int sectionIndex
        required property int firstRow
        required property int tileCount

        width: list.viewWidth
        height: isHeader ? Kirigami.Units.gridUnit * 2.4 : list.cell

        Loader {
            anchors.fill: parent
            sourceComponent: row.isHeader ? headerComponent : tilesComponent
        }

        Component {
            id: headerComponent
            Item {
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        source: row.collapsed ? "arrow-right" : "arrow-down"
                        width: Kirigami.Units.iconSizes.small
                        height: width
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    QQC2.Label {
                        text: row.label
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                TapHandler {
                    onTapped: list.gridModel.toggleSection(row.sectionIndex)
                }
                TapHandler {
                    // double click on a date header: the day as a film
                    enabled: EasterEggController.enabled
                    onDoubleTapped: list.dayFilmRequested(list.gridModel.mediaIdAt(row.firstRow))
                }
            }
        }

        Component {
            id: tilesComponent
            Item {
                Repeater {
                    model: MediaRangeModel {
                        source: list.gridModel
                        first: row.firstRow
                        count: row.tileCount
                    }
                    delegate: MediaTile {
                        required property int index
                        x: index * list.cell
                        width: list.cell
                        height: list.cell
                        onClicked: modifiers => list.tileClicked(row.firstRow + index, modifiers)
                    }
                }
            }
        }
    }

    // Rubber band selection on free space (mouse drag)
    property point bandStart
    property rect band: Qt.rect(0, 0, 0, 0)

    DragHandler {
        id: bandDrag
        target: null
        acceptedDevices: PointerDevice.Mouse
        acceptedButtons: Qt.LeftButton
        grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfDifferentType
        onActiveChanged: {
            if (!active) {
                list.band = Qt.rect(0, 0, 0, 0);
            } else {
                list.bandStart = Qt.point(centroid.pressPosition.x, centroid.pressPosition.y + list.contentY);
            }
        }
        onCentroidChanged: {
            if (!active) {
                return;
            }
            const x1 = Math.min(list.bandStart.x, centroid.position.x);
            const y1 = Math.min(list.bandStart.y, centroid.position.y + list.contentY);
            const x2 = Math.max(list.bandStart.x, centroid.position.x);
            const y2 = Math.max(list.bandStart.y, centroid.position.y + list.contentY);
            list.band = Qt.rect(x1, y1, x2 - x1, y2 - y1);
            list.selectInBand((centroid.modifiers & Qt.ControlModifier) !== 0);
        }
    }

    function selectInBand(additive: bool): void {
        const ids = [];
        for (let i = 0; i < contentItem.children.length; ++i) {
            const item = contentItem.children[i];
            if (item.isHeader === undefined || item.isHeader) {
                continue;
            }
            if (item.y + item.height < band.y || item.y > band.y + band.height) {
                continue;
            }
            for (let t = 0; t < item.tileCount; ++t) {
                const tx = t * cell;
                if (tx + cell >= band.x && tx <= band.x + band.width) {
                    ids.push(gridModel.mediaIdAt(item.firstRow + t));
                }
            }
        }
        gridModel.selectIds(ids, additive);
    }

    Rectangle {
        visible: list.band.width > 0 || list.band.height > 0
        x: list.band.x
        y: list.band.y - list.contentY
        width: list.band.width
        height: list.band.height
        color: Qt.alpha(Kirigami.Theme.highlightColor, 0.25)
        border.color: Kirigami.Theme.highlightColor
        z: 10
    }
}
