import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Right side panel: location (copyable path, size) and EXIF values.
QQC2.ScrollView {
    id: panel

    property var info: ({})
    property bool showAll: false
    property double mediaId: 0

    function focusTags(): void {
        tagsSection.expanded = true;
        tagChips.focusInput();
    }

    implicitWidth: Kirigami.Units.gridUnit * 20
    contentWidth: availableWidth

    ColumnLayout {
        width: panel.availableWidth
        spacing: 0

        ExpandableSection {
            Layout.fillWidth: true
            title: i18n("Location")
            expanded: Settings.detailsStorageExpanded
            onToggled: e => { Settings.detailsStorageExpanded = e; Settings.save(); }

            QQC2.Label { text: i18n("Path"); font.bold: true }
            QQC2.TextArea {
                Layout.fillWidth: true
                readOnly: true
                wrapMode: TextEdit.WrapAnywhere
                text: panel.info.path ?? ""
                background: null
                padding: 0
                selectByMouse: true
            }
            QQC2.Button {
                text: i18n("Copy path")
                icon.name: "edit-copy"
                onClicked: { copier.text = panel.info.path ?? ""; copier.selectAll(); copier.copy(); }
                QQC2.TextField { id: copier; visible: false }
            }
            QQC2.Label { text: i18n("Size"); font.bold: true }
            QQC2.Label { text: panel.info.size ?? "" }
        }

        ExpandableSection {
            id: tagsSection
            Layout.fillWidth: true
            title: i18n("Tags")
            expanded: Settings.detailsTagsExpanded
            onToggled: e => { Settings.detailsTagsExpanded = e; Settings.save(); }

            TagChips {
                id: tagChips
                Layout.fillWidth: true
                mediaIds: panel.mediaId ? [panel.mediaId] : []
            }
        }

        ExpandableSection {
            Layout.fillWidth: true
            title: i18n("Photo details")
            expanded: Settings.detailsExifExpanded
            onToggled: e => { Settings.detailsExifExpanded = e; Settings.save(); }

            Repeater {
                model: panel.info.curated ?? []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label { text: modelData.label; font.bold: true }
                    QQC2.Label { Layout.fillWidth: true; text: modelData.value; wrapMode: Text.Wrap }
                }
            }
            QQC2.Button {
                text: panel.showAll ? i18n("Show fewer") : i18n("Show all")
                onClicked: panel.showAll = !panel.showAll
            }
            Repeater {
                model: panel.showAll ? (panel.info.all ?? []) : []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label { text: modelData.label; font.pixelSize: Kirigami.Theme.smallFont.pixelSize; opacity: 0.7 }
                    QQC2.Label { Layout.fillWidth: true; text: modelData.value; wrapMode: Text.WrapAnywhere }
                }
            }
        }
    }
}
