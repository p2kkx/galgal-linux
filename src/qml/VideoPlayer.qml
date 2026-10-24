import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtMultimedia
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Video with play/pause, ±5 s, 2× speed, position bar and zoom/pan (Ctrl+wheel or double click, drag when zoomed).
Item {
    id: root

    property url source
    property string errorText: ""
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    property bool fast: false
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property alias duration: player.duration

    clip: true

    function toggle(): void {
        if (playing) {
            player.pause();
        } else {
            player.play();
        }
    }
    function seekBy(delta: int): void {
        player.position = VideoController.clampSeek(player.position, delta, player.duration);
    }
    function clampPan(): void {
        const mx = (zoom - 1) * width / 2, my = (zoom - 1) * height / 2;
        panX = Math.max(-mx, Math.min(mx, panX));
        panY = Math.max(-my, Math.min(my, panY));
    }
    function setZoom(z: real): void {
        zoom = Math.max(1, Math.min(8, z));
        if (zoom === 1) {
            panX = 0;
            panY = 0;
        }
        clampPan();
    }
    function formatTime(ms: real): string {
        const total = Math.max(0, Math.round(ms / 1000));
        const m = Math.floor(total / 60);
        const s = total % 60;
        return m + ":" + (s < 10 ? "0" : "") + s;
    }

    MediaPlayer {
        id: player
        source: root.source
        videoOutput: output
        audioOutput: AudioOutput {}
        playbackRate: root.fast ? 2 : 1
        onErrorOccurred: (error, errorString) => root.errorText = errorString
        onSourceChanged: {
            root.errorText = "";
            root.setZoom(1);
            if (source.toString() !== "") {
                play();
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    Item {
        id: stage
        width: root.width
        height: root.height
        x: root.panX
        y: root.panY
        scale: root.zoom
        VideoOutput {
            id: output
            anchors.fill: parent
            fillMode: VideoOutput.PreserveAspectFit
        }
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton
        onTapped: root.toggle()
        onDoubleTapped: root.setZoom(root.zoom > 1 ? 1 : 2)
    }
    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: event => root.setZoom(root.zoom * (event.angleDelta.y > 0 ? 1.15 : 1 / 1.15))
    }
    DragHandler {
        enabled: root.zoom > 1
        target: null
        property real startX
        property real startY
        onActiveChanged: if (active) { startX = root.panX; startY = root.panY; }
        onTranslationChanged: {
            root.panX = startX + translation.x;
            root.panY = startY + translation.y;
            root.clampPan();
        }
    }

    QQC2.Label {
        visible: root.errorText !== ""
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: i18n("This video cannot be played: %1", root.errorText)
        color: "white"
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: bar.implicitHeight + Kirigami.Units.largeSpacing
        color: "#99000000"

        RowLayout {
            id: bar
            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            QQC2.ToolButton {
                icon.name: root.playing ? "media-playback-pause" : "media-playback-start"
                icon.color: "white"
                text: root.playing ? i18n("Pause") : i18n("Play")
                display: QQC2.AbstractButton.IconOnly
                onClicked: root.toggle()
            }
            QQC2.ToolButton {
                icon.name: "media-seek-backward"
                icon.color: "white"
                text: i18n("Back 5 seconds")
                display: QQC2.AbstractButton.IconOnly
                onClicked: root.seekBy(-VideoController.kSeekStepMs)
            }
            QQC2.ToolButton {
                icon.name: "media-seek-forward"
                icon.color: "white"
                text: i18n("Forward 5 seconds")
                display: QQC2.AbstractButton.IconOnly
                onClicked: root.seekBy(VideoController.kSeekStepMs)
            }
            QQC2.Label {
                text: root.formatTime(player.position)
                color: "white"
            }
            QQC2.Slider {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, player.duration)
                value: player.position
                enabled: player.duration > 0
                onMoved: player.position = value
            }
            QQC2.Label {
                text: root.formatTime(player.duration)
                color: "white"
            }
            QQC2.ToolButton {
                text: "2×"
                checkable: true
                checked: root.fast
                onToggled: root.fast = checked
                QQC2.ToolTip.text: i18n("Double speed")
                QQC2.ToolTip.visible: hovered
            }
        }
    }
}
