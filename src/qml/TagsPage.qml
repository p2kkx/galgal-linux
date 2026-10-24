import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// All tags as bubbles: size follows how often a tag is used. Click shows the matching media.
Kirigami.ScrollablePage {
    id: page

    signal tagRequested(string name)

    property var counts: []
    property string menuTag: ""

    title: i18n("Tags")

    function reload(): void {
        counts = TagController.tagCounts(Settings.tagMinConfidence);
    }
    Component.onCompleted: reload()

    Connections {
        target: TagController
        function onTagsChanged() { page.reload(); }
    }

    readonly property var palette: ["#e57373", "#ffb74d", "#fff176", "#81c784", "#4db6ac", "#64b5f6", "#9575cd", "#f06292"]

    QQC2.Menu {
        id: tagMenu
        QQC2.MenuItem {
            text: i18n("Rename or merge…")
            icon.name: "edit-rename"
            onTriggered: { renameField.text = page.menuTag; renameDialog.open(); }
        }
        QQC2.Menu {
            title: i18n("Color")
            Repeater {
                model: page.palette
                delegate: QQC2.MenuItem {
                    required property string modelData
                    text: modelData
                    icon.color: modelData
                    icon.name: "format-fill-color"
                    onTriggered: TagController.setColor(page.menuTag, modelData)
                }
            }
            QQC2.MenuItem {
                text: i18n("No color")
                onTriggered: TagController.setColor(page.menuTag, "")
            }
        }
    }

    Kirigami.PromptDialog {
        id: renameDialog
        title: i18n("Rename tag")
        subtitle: i18n("If the new name already exists, both tags are merged.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: if (renameField.text.trim() !== "") TagController.renameTag(page.menuTag, renameField.text)
        onOpened: renameField.forceActiveFocus()
        QQC2.TextField {
            id: renameField
            onAccepted: renameDialog.accept()
        }
    }

    Flow {
        spacing: Kirigami.Units.largeSpacing

        Repeater {
            model: page.counts
            delegate: Item {
                id: bubble
                required property var modelData
                readonly property real edge: Kirigami.Units.gridUnit * (4 + 2 * Math.log(modelData.count + 1))

                width: edge
                height: edge

                Rectangle {
                    anchors.fill: parent
                    radius: Kirigami.Units.smallSpacing
                    color: bubble.modelData.color !== "" ? bubble.modelData.color : Kirigami.Theme.alternateBackgroundColor
                    clip: true

                    Image {
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        sourceSize: Qt.size(width, height)
                        source: bubble.modelData.sampleMediaId > 0 ? "image://thumb/" + bubble.modelData.sampleMediaId : ""
                    }
                    Rectangle {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                        height: label.implicitHeight + Kirigami.Units.smallSpacing * 2
                        color: bubble.modelData.color !== "" ? bubble.modelData.color : "#b0000000"
                        QQC2.Label {
                            id: label
                            anchors.fill: parent
                            anchors.margins: Kirigami.Units.smallSpacing
                            elide: Text.ElideRight
                            text: bubble.modelData.name + " (" + bubble.modelData.count + ")"
                            color: bubble.modelData.color !== ""
                                ? (Kirigami.ColorUtils.brightnessForColor(parent.color) === Kirigami.ColorUtils.Light ? "black" : "white")
                                : "white"
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            page.menuTag = bubble.modelData.name;
                            tagMenu.popup();
                        } else {
                            page.tagRequested(bubble.modelData.name);
                        }
                    }
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: page.counts.length === 0
        text: i18n("No tags yet")
        explanation: i18n("Select photos in the gallery and press T to add tags.")
    }
}
