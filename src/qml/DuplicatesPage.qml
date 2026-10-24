import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Groups of pictures that look the same, the best copy starred. Looking only: delete from the gallery.
Kirigami.ScrollablePage {
    id: page

    signal showInGallery(double mediaId)

    title: i18n("Find duplicates")

    Component.onCompleted: DuplicatesController.scan(Settings.excludedFolders)

    actions: [
        Kirigami.Action {
            text: DuplicatesController.scanning ? i18n("Stop") : i18n("Search again")
            icon.name: DuplicatesController.scanning ? "process-stop" : "view-refresh"
            onTriggered: DuplicatesController.scanning ? DuplicatesController.cancel() : DuplicatesController.scan(Settings.excludedFolders)
        }
    ]

    ListView {
        id: list
        model: DuplicatesController.groups()
        spacing: Kirigami.Units.largeSpacing
        Connections {
            target: DuplicatesController
            function onGroupsChanged() { list.model = DuplicatesController.groups(); }
        }

        header: QQC2.ProgressBar {
            width: list.width
            visible: DuplicatesController.scanning
            from: 0
            to: Math.max(1, DuplicatesController.progressTotal)
            value: DuplicatesController.progressDone
            indeterminate: DuplicatesController.progressTotal === 0
        }

        delegate: Kirigami.AbstractCard {
            id: card
            required property var modelData
            required property int index
            width: list.width
            contentItem: ColumnLayout {
                QQC2.Label {
                    text: i18np("%1 copy", "%1 copies", card.modelData.items.length)
                    font.bold: true
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: card.modelData.items
                        delegate: ColumnLayout {
                            id: item
                            required property var modelData
                            width: Kirigami.Units.gridUnit * 10
                            Image {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 10
                                Layout.preferredHeight: Kirigami.Units.gridUnit * 7
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                sourceSize: Qt.size(400, 280)
                                source: "image://thumb/" + item.modelData.id
                                Kirigami.Icon {
                                    visible: item.modelData.best
                                    source: "starred-symbolic"
                                    width: Kirigami.Units.iconSizes.smallMedium
                                    height: width
                                    anchors { top: parent.top; right: parent.right; margins: Kirigami.Units.smallSpacing }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: page.showInGallery(item.modelData.id)
                                }
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: item.modelData.path
                                elide: Text.ElideMiddle
                                font: Kirigami.Theme.smallFont
                            }
                            QQC2.Label {
                                text: i18n("%1 × %2 px, %3 KB", item.modelData.width, item.modelData.height, Math.round(item.modelData.size / 1024))
                                opacity: 0.7
                                font: Kirigami.Theme.smallFont
                            }
                        }
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !DuplicatesController.scanning
            text: i18n("No duplicates found")
            explanation: i18n("Pictures that look alike are listed here. Nothing is deleted from this page.")
        }
    }
}
