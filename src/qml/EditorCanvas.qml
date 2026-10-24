import QtQuick
import QtQuick.Shapes
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// The picture being edited plus the interaction layer of the active tool ("crop", "adjust", "pen", "pixelate").
Item {
    id: root

    property var controller
    property string tool: "adjust"
    property color penColor: "#f44336"
    property real penWidth: 0.008   // fraction of the longer source edge
    property real cropRatio: 0      // width / height, 0 = free

    readonly property alias area: area

    // The crop tool shows the whole picture and edits the crop rectangle on it.
    function resetCropBox(): void {
        crop.fraction = controller.cropInView();
    }
    function applyCrop(): void {
        const f = crop.fraction;
        controller.setCrop(controller.viewToSourceRect(Qt.rect(f.x, f.y, f.width, f.height), true));
    }
    function clearCrop(): void {
        controller.setCrop(Qt.rect(0, 0, 1, 1));
        resetCropBox();
    }

    onToolChanged: {
        controller.showFull = tool === "crop";
        if (tool === "crop") {
            resetCropBox();
        }
    }

    Connections {
        target: root.controller
        // rotation, undo/redo and loading all end up here; the box follows the committed crop
        function onStateChanged() { if (root.tool === "crop") root.resetCropBox(); }
        function onLoadedChanged() { if (root.tool === "crop") root.resetCropBox(); }
    }

    Rectangle {
        anchors.fill: parent
        color: "#202020"
    }

    Image {
        id: img
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        fillMode: Image.PreserveAspectFit
        cache: false
        asynchronous: false
        smooth: true
        source: root.controller && root.controller.loaded && width > 0 ? "image://editor/" + root.controller.revision : ""
        sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
    }

    // exactly the painted picture: overlays work in its pixels
    Item {
        id: area
        x: img.x + (img.width - img.paintedWidth) / 2
        y: img.y + (img.height - img.paintedHeight) / 2
        width: img.paintedWidth
        height: img.paintedHeight

        CropOverlay {
            id: crop
            anchors.fill: parent
            visible: root.tool === "crop"
            ratio: root.cropRatio
        }

        // pen
        property var points: []
        readonly property real penPixels: root.controller && root.controller.outputSize.width > 0
            ? root.penWidth * Math.max(root.controller.sourceSize.width, root.controller.sourceSize.height) * width / root.controller.outputSize.width
            : 2

        Shape {
            anchors.fill: parent
            visible: root.tool === "pen" && area.points.length > 0
            ShapePath {
                strokeColor: root.penColor
                strokeWidth: Math.max(1, area.penPixels)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathPolyline { path: area.points }
            }
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.tool === "pen"
            cursorShape: Qt.CrossCursor
            onPressed: mouse => { area.points = [Qt.point(mouse.x, mouse.y)]; }
            onPositionChanged: mouse => {
                const last = area.points[area.points.length - 1];
                const p = Qt.point(Math.max(0, Math.min(area.width, mouse.x)), Math.max(0, Math.min(area.height, mouse.y)));
                if (Math.abs(p.x - last.x) + Math.abs(p.y - last.y) >= 2) {
                    area.points = area.points.concat([p]);
                }
            }
            onReleased: {
                const pts = [];
                for (const p of area.points) {
                    pts.push(root.controller.viewToSource(Qt.point(p.x / area.width, p.y / area.height), false));
                }
                area.points = [];
                if (pts.length > 0) {
                    root.controller.addStroke(root.penColor, root.penWidth, pts);
                }
            }
        }

        // pixelate
        property rect dragRect: Qt.rect(0, 0, 0, 0)
        function dragFraction(): rect {
            return Qt.rect(dragRect.x / width, dragRect.y / height, dragRect.width / width, dragRect.height / height);
        }

        Rectangle {
            visible: root.tool === "pixelate" && area.dragRect.width > 0
            x: area.dragRect.x
            y: area.dragRect.y
            width: area.dragRect.width
            height: area.dragRect.height
            color: "transparent"
            border.color: "white"
            border.width: 1
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.tool === "pixelate"
            cursorShape: Qt.CrossCursor
            property point start
            function update(mouse): void {
                const x = Math.max(0, Math.min(area.width, mouse.x));
                const y = Math.max(0, Math.min(area.height, mouse.y));
                area.dragRect = Qt.rect(Math.min(start.x, x), Math.min(start.y, y), Math.abs(x - start.x), Math.abs(y - start.y));
                root.controller.setPixelatePreview(root.controller.viewToSourceRect(area.dragFraction(), false));
            }
            onPressed: mouse => { start = Qt.point(mouse.x, mouse.y); area.dragRect = Qt.rect(mouse.x, mouse.y, 0, 0); }
            onPositionChanged: mouse => update(mouse)
            onReleased: mouse => {
                update(mouse);
                if (area.dragRect.width > 2 && area.dragRect.height > 2) {
                    root.controller.addPixelate(root.controller.viewToSourceRect(area.dragFraction(), false));
                } else {
                    root.controller.clearPixelatePreview();
                }
                area.dragRect = Qt.rect(0, 0, 0, 0);
            }
        }
    }

    QQC2.BusyIndicator {
        anchors.centerIn: parent
        running: root.controller && root.controller.busy
        visible: running
    }
    // swallow input while loading or saving
    MouseArea {
        anchors.fill: parent
        enabled: root.controller && root.controller.busy
        hoverEnabled: true
    }
}
