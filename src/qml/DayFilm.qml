import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Day film: the pictures of one day as an old flip-book film (sepia, grain, flicker, burn holes, perforation).
// Holding the mouse button plays in slow motion.
Rectangle {
    id: root

    property var ids: []
    property int frame: 0
    property bool slow: false

    function play(dayIds: var): void {
        ids = dayIds;
        frame = 0;
        visible = ids.length > 0;
        ticker.restart();
        forceActiveFocus();
    }
    function stop(): void {
        ticker.stop();
        visible = false;
    }

    anchors.fill: parent
    visible: false
    color: "black"
    focus: visible
    Keys.onEscapePressed: root.stop()

    Timer {
        id: ticker
        interval: root.slow ? 1100 : 380
        repeat: true
        onTriggered: {
            if (root.frame + 1 >= root.ids.length) {
                root.stop();
            } else {
                root.frame += 1;
            }
        }
    }

    Item {
        id: picture
        anchors.fill: parent
        anchors.leftMargin: Kirigami.Units.gridUnit * 3
        anchors.rightMargin: Kirigami.Units.gridUnit * 3
        Image {
            id: frameImage
            anchors.fill: parent
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            source: root.ids.length > 0 ? "image://viewer/" + root.ids[root.frame] : ""
            layer.enabled: true
            layer.effect: MultiEffect {
                colorization: 0.85
                colorizationColor: "#8a5a2b"
                saturation: -0.5
                contrast: 0.15
                brightness: flicker.value
            }
        }
        // flicker of the projector lamp
        QtObject {
            id: flicker
            property real value: 0
        }
        Timer {
            interval: 70
            running: root.visible
            repeat: true
            onTriggered: flicker.value = (Math.random() - 0.5) * 0.18
        }
        // film grain: a few light and dark specks, redrawn every frame
        Canvas {
            id: grain
            anchors.fill: parent
            opacity: 0.35
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                for (let i = 0; i < 260; ++i) {
                    ctx.fillStyle = Math.random() < 0.5 ? "rgba(255,255,255,0.7)" : "rgba(0,0,0,0.7)";
                    ctx.fillRect(Math.random() * width, Math.random() * height, 1 + Math.random() * 2, 1 + Math.random() * 2);
                }
            }
            Timer { interval: 90; running: root.visible; repeat: true; onTriggered: grain.requestPaint() }
        }
        // burn holes: now and then a dark blob grows in the frame
        Rectangle {
            id: burn
            property bool on: false
            width: Kirigami.Units.gridUnit * (2 + Math.random() * 4)
            height: width
            radius: width / 2
            visible: on
            color: "#0a0500"
            opacity: 0.7
            x: Math.random() * (parent.width - width)
            y: Math.random() * (parent.height - height)
        }
        Connections {
            target: root
            function onFrameChanged() { burn.on = Math.random() < 0.18; }
        }
    }
    // perforation
    Repeater {
        model: 2
        delegate: Column {
            required property int index
            x: index === 0 ? Kirigami.Units.gridUnit * 0.6 : root.width - Kirigami.Units.gridUnit * 2
            y: -((root.frame * 37) % 60) // the holes run along with the film
            spacing: Kirigami.Units.gridUnit * 1.2
            Repeater {
                model: Math.ceil(root.height / (Kirigami.Units.gridUnit * 2.4)) + 3
                delegate: Rectangle {
                    width: Kirigami.Units.gridUnit * 1.4
                    height: Kirigami.Units.gridUnit * 1.2
                    radius: 3
                    color: "#1b1b1b"
                    border.color: "#3a3a3a"
                }
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        onPressed: root.slow = true
        onReleased: root.slow = false
        onDoubleClicked: root.stop()
    }
    QQC2.Label {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; margins: Kirigami.Units.largeSpacing }
        text: root.ids.length > 0 ? (root.frame + 1) + " / " + root.ids.length : ""
        color: "#d8c9a8"
    }
}
