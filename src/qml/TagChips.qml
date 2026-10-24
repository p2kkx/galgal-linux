import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Tags of one medium as chips (× removes) plus an input field. Several tags are separated by ";".
ColumnLayout {
    id: root

    property var mediaIds: []
    property var tags: []
    property var suggestions: []

    function reload(): void {
        tags = mediaIds.length === 1 ? TagController.tagsOf(mediaIds[0]) : [];
    }
    function focusInput(): void {
        input.forceActiveFocus();
    }
    function add(text: string): void {
        TagController.addTags(root.mediaIds, text);
        input.text = "";
        suggestions = [];
    }

    onMediaIdsChanged: reload()
    Component.onCompleted: reload()

    Connections {
        target: TagController
        function onTagsChanged() { root.reload(); }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing

        Repeater {
            model: root.tags
            delegate: Rectangle {
                id: chip
                required property var modelData
                readonly property bool hasColor: modelData.color !== ""
                readonly property bool isAuto: modelData.source === 1

                implicitWidth: chipRow.implicitWidth + Kirigami.Units.largeSpacing
                implicitHeight: chipRow.implicitHeight + Kirigami.Units.smallSpacing
                radius: height / 2
                color: hasColor ? modelData.color : Kirigami.Theme.alternateBackgroundColor
                border.width: isAuto ? 1 : 0
                border.color: Kirigami.Theme.disabledTextColor

                RowLayout {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: 0
                    QQC2.Label {
                        Layout.leftMargin: Kirigami.Units.smallSpacing
                        text: chip.modelData.name
                        font.italic: chip.isAuto
                        color: chip.hasColor
                            ? (Kirigami.ColorUtils.brightnessForColor(chip.color) === Kirigami.ColorUtils.Light ? "black" : "white")
                            : Kirigami.Theme.textColor
                    }
                    QQC2.ToolButton {
                        icon.name: "window-close-symbolic"
                        display: QQC2.AbstractButton.IconOnly
                        implicitWidth: Kirigami.Units.iconSizes.smallMedium
                        implicitHeight: Kirigami.Units.iconSizes.smallMedium
                        text: i18n("Remove tag")
                        onClicked: TagController.removeTag(root.mediaIds, chip.modelData.name)
                    }
                }
                HoverHandler { id: hover }
                QQC2.ToolTip.visible: hover.hovered && chip.isAuto
                QQC2.ToolTip.text: i18n("Automatic tag, confidence %1 %", Math.round(chip.modelData.confidence * 100))
            }
        }
    }

    QQC2.TextField {
        id: input
        Layout.fillWidth: true
        placeholderText: i18n("Add tag…")
        enabled: root.mediaIds.length > 0
        onTextEdited: {
            const token = text.split(";").pop().trim();
            root.suggestions = token.length > 0 ? TagController.suggest(token) : [];
        }
        onAccepted: root.add(text)
    }

    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        visible: root.suggestions.length > 0
        Repeater {
            model: root.suggestions
            delegate: QQC2.Button {
                required property string modelData
                flat: true
                text: modelData
                onClicked: root.add(modelData)
            }
        }
    }

    QQC2.Label {
        Layout.fillWidth: true
        visible: root.mediaIds.length === 1 && !TagController.canWriteToFile(root.mediaIds[0])
        text: i18n("Tags only saved in galgal")
        wrapMode: Text.Wrap
        font: Kirigami.Theme.smallFont
        opacity: 0.7
    }
}
