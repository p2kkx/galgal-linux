import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtMultimedia
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Video editor: trim with two handles on the time line, crop with the same overlay as the photo editor, save as a copy or
// replace the original.
Kirigami.Page {
    id: page

    property double mediaId: 0
    property double startMs: 0
    property double endMs: 0
    property real ratio: 0
    property bool cropping: false

    signal closeRequested

    title: i18n("Edit video")
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar

    function formatTime(ms: real): string {
        const total = Math.max(0, ms / 1000);
        const m = Math.floor(total / 60);
        const s = (total % 60).toFixed(1);
        return m + ":" + (s < 10 ? "0" : "") + s;
    }
    function cropFraction(): rect {
        if (!page.cropping) {
            return Qt.rect(0, 0, 0, 0);
        }
        return crop.fraction; // fraction of the visible picture = of the video
    }

    MediaPlayer {
        id: player
        source: VideoController.sourceFor(page.mediaId)
        videoOutput: output
        audioOutput: AudioOutput {}
        onDurationChanged: { if (player.duration > 0 && page.endMs === 0) { page.endMs = player.duration; } }
        onMediaStatusChanged: { if (mediaStatus === MediaPlayer.LoadedMedia) { pause(); } } // shows the first frame
        onPositionChanged: if (playbackState === MediaPlayer.PlayingState && position >= page.endMs) { pause(); position = page.endMs; }
    }

    Kirigami.PromptDialog {
        id: saveDialog
        title: i18n("Save video")
        subtitle: i18n("Replace the original or keep it and save the result as a copy?")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Replace original")
                icon.name: "document-save"
                onTriggered: { saveDialog.close(); VideoController.startExport(page.mediaId, page.startMs, page.endMs, page.cropFraction(), true); }
            },
            Kirigami.Action {
                text: i18n("Save as copy")
                icon.name: "document-save-as"
                onTriggered: { saveDialog.close(); VideoController.startExport(page.mediaId, page.startMs, page.endMs, page.cropFraction(), false); }
            }
        ]
    }
    Kirigami.PromptDialog {
        id: discardDialog
        title: i18n("Discard changes?")
        subtitle: i18n("The edits have not been saved.")
        standardButtons: Kirigami.Dialog.Discard | Kirigami.Dialog.Cancel
        onDiscarded: { discardDialog.close(); page.closeRequested(); }
    }

    readonly property bool dirty: startMs > 0 || (player.duration > 0 && endMs < player.duration) || cropping
    function tryClose(): void {
        if (VideoController.exporting) {
            return;
        }
        dirty ? discardDialog.open() : closeRequested();
    }
    onBackRequested: event => { if (dirty) { event.accepted = true; discardDialog.open(); } }

    Connections {
        target: VideoController
        function onExportFinished(ok, pathOrMessage) {
            if (ok) {
                applicationWindow().showPassiveNotification(i18n("Saved %1", pathOrMessage.split("/").pop()));
                page.closeRequested();
            } else {
                applicationWindow().showPassiveNotification(pathOrMessage);
            }
        }
    }

    actions: [
        Kirigami.Action {
            text: i18n("Save…")
            icon.name: "document-save"
            enabled: page.dirty && !VideoController.exporting && page.endMs > page.startMs
            onTriggered: saveDialog.open()
        },
        Kirigami.Action {
            text: i18n("Close")
            icon.name: "window-close"
            onTriggered: page.tryClose()
        }
    ]
    Shortcut { sequences: ["Escape"]; enabled: page.isCurrentPage; onActivated: page.tryClose() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Kirigami.Units.gridUnit * 10
            color: "black"

            VideoOutput {
                id: output
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                fillMode: VideoOutput.PreserveAspectFit
            }
            // overlay exactly on the picture
            CropOverlay {
                id: crop
                visible: page.cropping
                x: output.x + output.contentRect.x
                y: output.y + output.contentRect.y
                width: output.contentRect.width
                height: output.contentRect.height
                ratio: page.ratio
            }
            TapHandler {
                enabled: !page.cropping
                onTapped: player.playbackState === MediaPlayer.PlayingState ? player.pause() : player.play()
            }
            QQC2.BusyIndicator {
                anchors.centerIn: parent
                running: VideoController.exporting
                visible: running
            }
        }

        Kirigami.Separator { Layout.fillWidth: true }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            QQC2.ProgressBar {
                Layout.fillWidth: true
                visible: VideoController.exporting
                from: 0
                to: 1
                value: exportValue
                property real exportValue: 0
                Connections {
                    target: VideoController
                    function onExportProgress(fraction) { exportValue = fraction; }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                QQC2.Label { text: i18n("Start %1", page.formatTime(page.startMs)) }
                QQC2.RangeSlider {
                    id: range
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, player.duration)
                    enabled: player.duration > 0 && !VideoController.exporting
                    function sync(): void {
                        first.value = page.startMs;
                        second.value = page.endMs > 0 ? page.endMs : to;
                    }
                    onToChanged: sync()
                    Component.onCompleted: sync()
                    first.onMoved: { page.startMs = first.value; player.position = first.value; }
                    second.onMoved: { page.endMs = second.value; player.position = Math.max(0, second.value - 100); }
                }
                QQC2.Label { text: i18n("End %1", page.formatTime(page.endMs)) }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                QQC2.ToolButton {
                    icon.name: player.playbackState === MediaPlayer.PlayingState ? "media-playback-pause" : "media-playback-start"
                    text: i18n("Play the selection")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: {
                        if (player.playbackState === MediaPlayer.PlayingState) {
                            player.pause();
                        } else {
                            if (player.position < page.startMs || player.position >= page.endMs) {
                                player.position = page.startMs;
                            }
                            player.play();
                        }
                    }
                }
                QQC2.Button {
                    text: i18n("Start here")
                    onClicked: { page.startMs = Math.min(player.position, page.endMs - 100); range.sync(); }
                }
                QQC2.Button {
                    text: i18n("End here")
                    onClicked: { page.endMs = Math.max(player.position, page.startMs + 100); range.sync(); }
                }
                Item { Layout.fillWidth: true }
                QQC2.Button {
                    text: page.cropping ? i18n("Remove crop") : i18n("Crop")
                    icon.name: "transform-crop"
                    checkable: true
                    checked: page.cropping
                    onClicked: { page.cropping = checked; if (checked) crop.fraction = Qt.rect(0, 0, 1, 1); }
                }
                QQC2.ButtonGroup { id: ratios }
                Repeater {
                    model: [
                        {label: i18n("Free"), value: 0},
                        {label: "1:1", value: 1},
                        {label: "4:3", value: 4 / 3},
                        {label: "3:2", value: 3 / 2},
                        {label: "16:9", value: 16 / 9}
                    ]
                    delegate: QQC2.Button {
                        required property var modelData
                        visible: page.cropping
                        text: modelData.label
                        checkable: true
                        checked: modelData.value === 0
                        QQC2.ButtonGroup.group: ratios
                        onClicked: page.ratio = modelData.value
                    }
                }
            }
        }
    }
}
