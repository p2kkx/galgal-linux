import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// What the analysis did and where it failed (newest first).
Kirigami.ScrollablePage {
    title: i18n("Analysis log")

    LogModel {
        id: log
        Component.onCompleted: reload()
    }
    Connections {
        target: AnalysisController
        function onRunFinished() { log.reload(); }
    }

    actions: [
        Kirigami.Action {
            text: i18n("Refresh")
            icon.name: "view-refresh"
            onTriggered: log.reload()
        }
    ]

    ListView {
        model: log
        delegate: QQC2.ItemDelegate {
            required property string message
            required property string time
            width: ListView.view.width
            contentItem: ColumnLayout {
                spacing: 0
                QQC2.Label { Layout.fillWidth: true; text: message; wrapMode: Text.Wrap }
                QQC2.Label { text: time; opacity: 0.7; font: Kirigami.Theme.smallFont }
            }
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            visible: parent.count === 0
            text: i18n("Nothing logged yet")
        }
    }
}
