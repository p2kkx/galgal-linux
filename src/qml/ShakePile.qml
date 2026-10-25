import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Shake pile (Konami code): the tiles drop into a heap of polaroids that can be pushed around.
Rectangle {
    id: root

    property var ids: []

    function drop(all: var): void {
        ids = EasterEggController.pickRandom(all, 24);
        visible = ids.length > 0;
    }

    anchors.fill: parent
    visible: false
    color: Qt.rgba(0, 0, 0, 0.55)
    MouseArea {
        anchors.fill: parent
        onDoubleClicked: root.visible = false
    }

    Repeater {
        model: root.ids
        delegate: Rectangle {
            id: polaroid
            required property int index
            required property double modelData
            readonly property real side: Math.min(root.width, root.height) * 0.28
            width: side
            height: side * 1.2
            color: "#f7f4ec"
            radius: 3
            border.color: "#d8d2c2"
            rotation: (Math.random() - 0.5) * 50
            x: root.width * 0.1 + Math.random() * (root.width * 0.8 - width)
            y: root.height - height - Math.random() * root.height * 0.35 // lands in the lower part, like a heap
            Component.onCompleted: {
                const targetY = y;
                y = -height;
                fall.to = targetY;
                fall.start();
            }
            NumberAnimation on y {
                id: fall
                running: false
                duration: 500 + polaroid.index * 60
                easing.type: Easing.OutBounce
            }
            Image {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: parent.width * 0.06 }
                height: parent.width - parent.width * 0.12
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                sourceSize: Qt.size(300, 300)
                source: "image://thumb/" + polaroid.modelData
            }
            DragHandler {
                onActiveChanged: if (active) polaroid.z = ++root.topZ
            }
        }
    }
    property int topZ: 1
    QQC2.Button {
        anchors { top: parent.top; right: parent.right; margins: Kirigami.Units.largeSpacing }
        text: i18n("Close")
        icon.name: "window-close"
        onClicked: root.visible = false
    }
}
