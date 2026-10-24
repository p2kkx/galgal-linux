import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Photo editor: crop, rotate, adjust, presets, pen and pixelate with undo/redo.
Kirigami.Page {
    id: page

    property double mediaId: 0
    property string tool: "adjust"
    property bool lastSaveReplaced: true
    property int gesture: 0
    property int gestureCounter: 0

    signal closeRequested

    title: i18n("Edit photo")
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar

    EditorController {
        id: editor
        onSaved: path => {
            GalleryController.rescan();
            applicationWindow().showPassiveNotification(page.lastSaveReplaced ? i18n("Photo saved") : i18n("Saved as %1", path.split("/").pop()));
            page.closeRequested();
        }
        onFailed: message => applicationWindow().showPassiveNotification(message)
    }

    Component.onCompleted: editor.load(mediaId)

    function tryClose(): void {
        if (editor.dirty) {
            discardDialog.open();
        } else {
            closeRequested();
        }
    }

    onBackRequested: event => {
        if (editor.dirty) {
            event.accepted = true;
            discardDialog.open();
        }
    }

    actions: [
        Kirigami.Action {
            text: i18n("Undo")
            icon.name: "edit-undo"
            shortcut: "Ctrl+Z"
            enabled: editor.canUndo
            onTriggered: editor.undo()
        },
        Kirigami.Action {
            text: i18n("Redo")
            icon.name: "edit-redo"
            shortcut: "Ctrl+Shift+Z"
            enabled: editor.canRedo
            onTriggered: editor.redo()
        },
        Kirigami.Action {
            text: i18n("Save…")
            icon.name: "document-save"
            shortcut: "Ctrl+S"
            enabled: editor.loaded && editor.dirty && !editor.busy
            onTriggered: saveDialog.open()
        },
        Kirigami.Action {
            text: i18n("Close")
            icon.name: "window-close"
            onTriggered: page.tryClose()
        }
    ]

    Shortcut { sequences: ["Ctrl+Y"]; onActivated: editor.redo() }
    Shortcut { sequences: ["Escape"]; enabled: page.isCurrentPage; onActivated: page.tryClose() }

    Kirigami.PromptDialog {
        id: saveDialog
        title: i18n("Save photo")
        subtitle: editor.canReplaceOriginal
            ? i18n("Replace the original or keep it and save the result as a copy?")
            : i18n("This format cannot be replaced. The result is saved as a JPEG copy.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Replace original")
                icon.name: "document-save"
                enabled: editor.canReplaceOriginal
                onTriggered: { page.lastSaveReplaced = true; editor.save(true); saveDialog.close(); }
            },
            Kirigami.Action {
                text: i18n("Save as copy")
                icon.name: "document-save-as"
                onTriggered: { page.lastSaveReplaced = false; editor.save(false); saveDialog.close(); }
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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        EditorCanvas {
            id: canvas
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Kirigami.Units.gridUnit * 10
            controller: editor
            tool: page.tool
            penColor: penColors.current
            penWidth: penWidthSlider.value
            cropRatio: cropOptions.ratio
        }

        Kirigami.Separator { Layout.fillWidth: true }

        // options of the active tool
        StackLayout {
            id: options
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.margins: Kirigami.Units.smallSpacing
            currentIndex: ["crop", "adjust", "pen", "pixelate"].indexOf(page.tool)

            Flow {
                id: cropOptions
                property real ratio: 0
                property bool portrait: false
                spacing: Kirigami.Units.smallSpacing

                QQC2.ButtonGroup { id: ratioGroup }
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
                        text: modelData.label
                        checkable: true
                        checked: modelData.value === 0
                        QQC2.ButtonGroup.group: ratioGroup
                        onClicked: cropOptions.ratio = cropOptions.portrait && modelData.value > 0 ? 1 / modelData.value : modelData.value
                    }
                }
                QQC2.Button {
                    text: i18n("Swap")
                    icon.name: "object-flip-horizontal"
                    enabled: cropOptions.ratio > 0 && cropOptions.ratio !== 1
                    onClicked: { cropOptions.portrait = !cropOptions.portrait; cropOptions.ratio = 1 / cropOptions.ratio; }
                }
                QQC2.Button {
                    text: i18n("Reset crop")
                    onClicked: canvas.clearCrop()
                }
                QQC2.Button {
                    text: i18n("Apply crop")
                    icon.name: "dialog-ok-apply"
                    highlighted: true
                    onClicked: canvas.applyCrop()
                }
            }

            ColumnLayout {
                spacing: Kirigami.Units.smallSpacing

                Repeater {
                    model: [
                        {key: "brightness", label: i18n("Brightness")},
                        {key: "contrast", label: i18n("Contrast")},
                        {key: "saturation", label: i18n("Saturation")}
                    ]
                    delegate: RowLayout {
                        id: sliderRow
                        required property var modelData
                        Layout.fillWidth: true
                        QQC2.Label { text: sliderRow.modelData.label; Layout.preferredWidth: Kirigami.Units.gridUnit * 6 }
                        QQC2.Slider {
                            id: slider
                            Layout.fillWidth: true
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                            from: -1
                            to: 1
                            stepSize: 0.01
                            value: editor[sliderRow.modelData.key]
                            onPressedChanged: if (pressed) page.gesture = ++page.gestureCounter
                            onMoved: editor.setAdjust(
                                sliderRow.modelData.key === "brightness" ? value : editor.brightness,
                                sliderRow.modelData.key === "contrast" ? value : editor.contrast,
                                sliderRow.modelData.key === "saturation" ? value : editor.saturation,
                                page.gesture)
                        }
                        QQC2.Label { text: Math.round(slider.value * 100); Layout.preferredWidth: Kirigami.Units.gridUnit * 2; horizontalAlignment: Text.AlignRight }
                    }
                }
                RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    QQC2.ButtonGroup { id: presetGroup }
                    Repeater {
                        model: [i18n("Original"), i18n("Warm"), i18n("Cool"), i18n("Vivid"), i18n("Black & white"), i18n("Sepia")]
                        delegate: QQC2.Button {
                            required property string modelData
                            required property int index
                            text: modelData
                            checkable: true
                            checked: editor.preset === index
                            QQC2.ButtonGroup.group: presetGroup
                            onClicked: editor.setPreset(index)
                        }
                    }
                }
            }

            RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Row {
                    id: penColors
                    property color current: "#f44336"
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: ["#f44336", "#ffeb3b", "#4caf50", "#2196f3", "#ffffff", "#000000"]
                        delegate: Rectangle {
                            required property string modelData
                            width: Kirigami.Units.gridUnit * 1.6
                            height: width
                            radius: width / 2
                            color: modelData
                            border.width: penColors.current == modelData ? 3 : 1
                            border.color: penColors.current == modelData ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                            MouseArea { anchors.fill: parent; onClicked: penColors.current = parent.modelData }
                        }
                    }
                }
                QQC2.Label { text: i18n("Width") }
                QQC2.Slider {
                    id: penWidthSlider
                    Layout.fillWidth: true
                    from: 0.002
                    to: 0.04
                    value: 0.008
                }
            }

            QQC2.Label {
                text: i18n("Drag a rectangle over the area to hide.")
            }
        }

        Kirigami.Separator { Layout.fillWidth: true }

        QQC2.ToolBar {
            Layout.fillWidth: true
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                QQC2.ButtonGroup { id: toolGroup }
                Repeater {
                    model: [
                        {key: "crop", label: i18n("Crop"), icon: "transform-crop"},
                        {key: "adjust", label: i18n("Adjust"), icon: "adjustlevels"},
                        {key: "pen", label: i18n("Pen"), icon: "draw-freehand"},
                        {key: "pixelate", label: i18n("Pixelate"), icon: "view-hidden"}
                    ]
                    delegate: QQC2.ToolButton {
                        required property var modelData
                        text: modelData.label
                        icon.name: modelData.icon
                        display: QQC2.AbstractButton.TextBesideIcon
                        checkable: true
                        checked: page.tool === modelData.key
                        QQC2.ButtonGroup.group: toolGroup
                        onClicked: page.tool = modelData.key
                    }
                }
                Kirigami.Separator { Layout.fillHeight: true }
                QQC2.ToolButton {
                    text: i18n("Rotate left")
                    icon.name: "object-rotate-left"
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: editor.rotate(false)
                }
                QQC2.ToolButton {
                    text: i18n("Rotate right")
                    icon.name: "object-rotate-right"
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: editor.rotate(true)
                }
                Item { Layout.fillWidth: true }
            }
        }
    }
}
