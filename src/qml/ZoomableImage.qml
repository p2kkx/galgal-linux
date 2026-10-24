import QtQuick
import org.kde.kirigami as Kirigami

// Fit-to-window image with wheel/pinch zoom, bounded pan and animated double-click zoom.
Item {
    id: root

    property string source // image://viewer/<id>?o=<n>, or a file URL when animated
    property bool animated: false
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    readonly property real maxZoom: 16
    readonly property bool loading: base.status === Image.Loading || base.status === Image.Null
    readonly property alias status: base.status

    signal navigate(int step)

    clip: true

    function clampPan(): void {
        const w = stage.width, h = stage.height;
        const pw = animated ? w : (base.paintedWidth || w), ph = animated ? h : (base.paintedHeight || h);
        const iw = pw * zoom, ih = ph * zoom;
        if (iw <= width) {
            panX = (width - w * zoom) / 2;
        } else {
            panX = Math.max(width - (w + pw) / 2 * zoom, Math.min(-(w - pw) / 2 * zoom, panX));
        }
        if (ih <= height) {
            panY = (height - h * zoom) / 2;
        } else {
            panY = Math.max(height - (h + ph) / 2 * zoom, Math.min(-(h - ph) / 2 * zoom, panY));
        }
    }

    function zoomAt(newZoom: real, p: point): void {
        const z = Math.max(1, Math.min(maxZoom, newZoom));
        const cx = (p.x - panX) / zoom, cy = (p.y - panY) / zoom;
        zoom = z;
        panX = p.x - cx * z;
        panY = p.y - cy * z;
        clampPan();
    }

    function reset(): void {
        anim.stop();
        zoom = 1;
        clampPan();
    }

    onSourceChanged: reset()
    onWidthChanged: clampPan()
    onHeightChanged: clampPan()

    // animated double-click zoom: interpolate zoom and keep the click point fixed
    property real animStart: 1
    property real animEnd: 1
    property point animPoint
    property real animT: 0
    onAnimTChanged: if (anim.running) zoomAt(animStart + (animEnd - animStart) * animT, animPoint)
    NumberAnimation {
        id: anim
        target: root
        property: "animT"
        from: 0
        to: 1
        duration: 180
        easing.type: Easing.OutCubic
    }
    function toggleZoom(p: point): void {
        animStart = zoom;
        animEnd = zoom > 1.01 ? 1 : 2.5;
        animPoint = p;
        anim.restart();
    }

    Item {
        id: stage
        width: root.width
        height: root.height
        x: root.panX
        y: root.panY
        scale: root.zoom
        transformOrigin: Item.TopLeft

        Image {
            id: base
            anchors.fill: parent
            visible: !root.animated
            source: root.animated ? "" : root.source
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(root.width * Screen.devicePixelRatio, root.height * Screen.devicePixelRatio)
            onPaintedWidthChanged: root.clampPan()
        }
        // full resolution once the user zooms in
        Image {
            id: detail
            anchors.fill: base
            visible: status === Image.Ready && root.zoom > 1.05
            source: !root.animated && root.zoom > 1.05 ? root.source : ""
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectFit
        }
        AnimatedImage {
            anchors.fill: parent
            visible: root.animated
            source: root.animated ? root.source : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }
    }

    // spinner only after 250 ms
    Timer {
        id: spinnerDelay
        interval: 250
        running: root.loading
    }
    Kirigami.LoadingPlaceholder {
        anchors.centerIn: parent
        visible: root.loading && !spinnerDelay.running
    }

    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: event => root.zoomAt(root.zoom * (event.angleDelta.y > 0 ? 1.15 : 1 / 1.15), point.position)
    }
    WheelHandler {
        acceptedModifiers: Qt.NoModifier
        onWheel: event => root.navigate(event.angleDelta.y > 0 ? -1 : 1)
    }
    PinchHandler {
        target: null
        onScaleChanged: delta => root.zoomAt(root.zoom * delta, centroid.position)
    }
    DragHandler {
        target: null
        enabled: root.zoom > 1.01
        onTranslationChanged: delta => {
            root.panX += delta.x;
            root.panY += delta.y;
            root.clampPan();
        }
    }
    TapHandler {
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.WithinBounds
        onDoubleTapped: (point, button) => root.toggleZoom(point.position)
    }
}
