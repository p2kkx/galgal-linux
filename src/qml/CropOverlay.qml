import QtQuick
import org.kde.kirigami as Kirigami

// Draggable crop rectangle inside the painted image. `fraction` (0…1 of the shown image) is the state, `ratio` is
// width / height (0 = free); the display has the image's aspect, so the ratio holds in display pixels too.
Item {
    id: root

    property real ratio: 0
    property rect fraction: Qt.rect(0, 0, 1, 1)
    readonly property rect box: Qt.rect(fraction.x * width, fraction.y * height, fraction.width * width, fraction.height * height)
    readonly property real minSize: Kirigami.Units.gridUnit * 2
    readonly property real handleSize: Kirigami.Units.gridUnit * 1.2

    function setBox(x: real, y: real, w: real, h: real): void {
        if (width > 0 && height > 0) {
            fraction = Qt.rect(x / width, y / height, w / width, h / height);
        }
    }
    // Shrinks the box around its centre until it has the wanted ratio.
    function applyRatio(): void {
        if (ratio <= 0 || box.width <= 0 || box.height <= 0) {
            return;
        }
        let w = box.width;
        let h = box.height;
        if (w / h > ratio) {
            w = h * ratio;
        } else {
            h = w / ratio;
        }
        setBox(box.x + (box.width - w) / 2, box.y + (box.height - h) / 2, w, h);
    }
    onRatioChanged: applyRatio()

    // dim everything outside the box
    Rectangle { color: "#99000000"; x: 0; y: 0; width: root.width; height: root.box.y }
    Rectangle { color: "#99000000"; x: 0; y: root.box.y + root.box.height; width: root.width; height: root.height - y }
    Rectangle { color: "#99000000"; x: 0; y: root.box.y; width: root.box.x; height: root.box.height }
    Rectangle { color: "#99000000"; x: root.box.x + root.box.width; y: root.box.y; width: root.width - x; height: root.box.height }

    Rectangle {
        x: root.box.x
        y: root.box.y
        width: root.box.width
        height: root.box.height
        color: "transparent"
        border.color: "white"
        border.width: 2

        // rule of thirds
        Repeater {
            model: 2
            Rectangle { required property int index; x: parent.width / 3 * (index + 1); width: 1; height: parent.height; color: "#88ffffff" }
        }
        Repeater {
            model: 2
            Rectangle { required property int index; y: parent.height / 3 * (index + 1); height: 1; width: parent.width; color: "#88ffffff" }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SizeAllCursor
            property point start
            property rect startBox
            onPressed: mouse => { start = mapToItem(root, mouse.x, mouse.y); startBox = root.box; }
            onPositionChanged: mouse => {
                const p = mapToItem(root, mouse.x, mouse.y);
                const x = Math.max(0, Math.min(root.width - startBox.width, startBox.x + p.x - start.x));
                const y = Math.max(0, Math.min(root.height - startBox.height, startBox.y + p.y - start.y));
                root.setBox(x, y, startBox.width, startBox.height);
            }
        }
    }

    // corners: sx/sy = -1 (left/top corner moves) or +1 (right/bottom corner moves)
    Repeater {
        model: [{sx: -1, sy: -1}, {sx: 1, sy: -1}, {sx: -1, sy: 1}, {sx: 1, sy: 1}]
        delegate: Rectangle {
            id: handle
            required property var modelData
            width: root.handleSize
            height: root.handleSize
            radius: width / 2
            color: "white"
            border.color: Kirigami.Theme.highlightColor
            border.width: 2
            x: (modelData.sx < 0 ? root.box.x : root.box.x + root.box.width) - width / 2
            y: (modelData.sy < 0 ? root.box.y : root.box.y + root.box.height) - height / 2

            MouseArea {
                anchors.fill: parent
                anchors.margins: -Kirigami.Units.smallSpacing
                property rect startBox
                onPressed: startBox = root.box
                onPositionChanged: mouse => {
                    const p = mapToItem(root, mouse.x, mouse.y);
                    const fixedX = handle.modelData.sx < 0 ? startBox.x + startBox.width : startBox.x;
                    const fixedY = handle.modelData.sy < 0 ? startBox.y + startBox.height : startBox.y;
                    const mx = Math.max(0, Math.min(root.width, p.x));
                    const my = Math.max(0, Math.min(root.height, p.y));
                    let w = Math.max(root.minSize, Math.abs(mx - fixedX));
                    let h = Math.max(root.minSize, Math.abs(my - fixedY));
                    if (root.ratio > 0) {
                        if (w / h > root.ratio) {
                            w = h * root.ratio;
                        } else {
                            h = w / root.ratio;
                        }
                    }
                    const x = handle.modelData.sx < 0 ? fixedX - w : fixedX;
                    const y = handle.modelData.sy < 0 ? fixedY - h : fixedY;
                    if (x < 0 || y < 0 || x + w > root.width || y + h > root.height) {
                        return; // would leave the image
                    }
                    root.setBox(x, y, w, h);
                }
            }
        }
    }
}
