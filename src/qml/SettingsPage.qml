import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Settings in sections: a list on the left, the cards of the chosen section on the right.
Kirigami.Page {
    id: page

    property int current: 0
    readonly property var sections: [
        {text: i18n("Appearance"), icon: "preferences-desktop-theme", file: "SettingsAppearance.qml"},
        {text: i18n("Library"), icon: "folder-pictures", file: "SettingsLibrary.qml"},
        {text: i18n("Nextcloud"), icon: "folder-cloud", file: "SettingsNextcloud.qml"},
        {text: i18n("Analysis"), icon: "system-run", file: "SettingsAnalysis.qml"},
        {text: i18n("Backup"), icon: "folder-sync", file: "SettingsBackup.qml"}
    ]

    title: i18n("Settings")
    padding: 0

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 13
            Layout.minimumWidth: Kirigami.Units.gridUnit * 13
            Layout.maximumWidth: Kirigami.Units.gridUnit * 13
            Layout.fillHeight: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: page.sections
                delegate: NavButton {
                    required property var modelData
                    required property int index
                    text: modelData.text
                    iconName: modelData.icon
                    selected: page.current === index
                    onClicked: page.current = index
                }
            }
            Item { Layout.fillHeight: true }
        }

        Kirigami.Separator {
            Layout.fillHeight: true
        }

        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            source: page.sections[page.current].file
        }
    }
}
