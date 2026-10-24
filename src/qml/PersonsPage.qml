import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// People as circles with the cropped face. Click shows their pictures, right click renames (or merges, if the name is taken).
Kirigami.Page {
    id: page

    signal personRequested(double personId, string name)
    signal logRequested

    title: i18n("People")
    padding: 0

    property double menuPerson: 0
    property string menuName: ""
    property double mergeFrom: 0
    property double mergeInto: 0
    property string mergeName: ""

    PersonsModel {
        id: persons
        Component.onCompleted: reload()
    }
    Connections {
        target: AnalysisController
        function onPersonsChanged() { persons.reload(); }
        function onMergeRequested(personId, otherId, name) {
            page.mergeFrom = personId;
            page.mergeInto = otherId;
            page.mergeName = name;
            mergeDialog.open();
        }
    }
    Connections {
        target: GalleryController
        function onLibraryChanged() { persons.reload(); }
    }

    actions: [
        Kirigami.Action {
            text: AnalysisController.running ? i18n("Stop analysis") : i18n("Analyse now")
            icon.name: AnalysisController.running ? "process-stop" : "system-run"
            onTriggered: {
                if (AnalysisController.running) {
                    AnalysisController.stop();
                } else {
                    AnalysisController.setRunOptions(Settings.mlFaces, Settings.mlTags, Settings.mlOcr, Settings.mlLargeModel, Settings.analysisOnlyOnAc, Settings.analysisOnlyUnmetered);
                    AnalysisController.start();
                }
            }
        },
        Kirigami.Action {
            text: i18n("Log")
            icon.name: "view-list-text"
            onTriggered: page.logRequested()
        }
    ]

    Kirigami.PromptDialog {
        id: renameDialog
        title: i18n("Name this person")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: AnalysisController.renamePerson(page.menuPerson, renameField.text)
        onOpened: { renameField.text = page.menuName; renameField.forceActiveFocus(); renameField.selectAll(); }
        QQC2.TextField {
            id: renameField
            placeholderText: i18n("Name")
            onAccepted: renameDialog.accept()
        }
    }
    Kirigami.PromptDialog {
        id: mergeDialog
        title: i18n("Merge people?")
        subtitle: i18n("“%1” already exists. Merge both into one person? This moves all faces to “%1”.", page.mergeName)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Merge")
                icon.name: "merge"
                onTriggered: { AnalysisController.mergePersons(page.mergeFrom, page.mergeInto); mergeDialog.close(); }
            }
        ]
    }
    QQC2.Menu {
        id: personMenu
        QQC2.MenuItem {
            text: i18n("Name…")
            icon.name: "edit-rename"
            onTriggered: renameDialog.open()
        }
    }

    GridView {
        id: grid
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        clip: true
        model: persons
        readonly property real circle: Kirigami.Units.gridUnit * 7
        cellWidth: Math.floor(width / Math.max(1, Math.floor(width / (circle + Kirigami.Units.largeSpacing * 2))))
        cellHeight: circle + Kirigami.Units.gridUnit * 3
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        delegate: Item {
            id: cell
            required property double personId
            required property string name
            required property bool named
            required property int imageCount
            required property double coverMediaId
            required property real coverX
            required property real coverY
            required property real coverW
            required property real coverH
            width: grid.cellWidth
            height: grid.cellHeight

            ColumnLayout {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Kirigami.Units.smallSpacing

                Item {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: grid.circle
                    Layout.preferredHeight: grid.circle

                    Rectangle {
                        id: circleMask
                        anchors.fill: parent
                        radius: width / 2
                        visible: false
                        layer.enabled: true
                    }
                    Item {
                        id: content
                        anchors.fill: parent
                        visible: false
                        layer.enabled: true
                        clip: true
                        Rectangle { anchors.fill: parent; color: Kirigami.Theme.alternateBackgroundColor }
                        // the face fills the circle: scale the whole thumbnail so that the face box is circle-sized
                        Image {
                            id: face
                            readonly property real side: Math.max(cell.coverW, cell.coverH, 0.05)
                            width: grid.circle / side
                            height: implicitWidth > 0 ? width * implicitHeight / implicitWidth : width
                            x: grid.circle / 2 - (cell.coverX + cell.coverW / 2) * width
                            y: grid.circle / 2 - (cell.coverY + cell.coverH / 2) * height
                            asynchronous: true
                            source: cell.coverMediaId > 0 ? "image://thumb/" + cell.coverMediaId : ""
                        }
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: content
                        maskEnabled: true
                        maskSource: circleMask
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                page.menuPerson = cell.personId;
                                page.menuName = cell.named ? cell.name : "";
                                personMenu.popup();
                            } else {
                                page.personRequested(cell.personId, cell.name);
                            }
                        }
                    }
                }
                QQC2.Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: grid.circle
                    text: cell.name
                    font.bold: cell.named
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                }
                QQC2.Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: i18np("%1 picture", "%1 pictures", cell.imageCount)
                    opacity: 0.7
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: grid.count === 0
        text: AnalysisController.facesAvailable ? i18n("No people found yet") : i18n("Face recognition is not available")
        explanation: AnalysisController.facesAvailable ? i18n("Start the analysis to find faces in your pictures.")
            : i18n("The face models are missing: %1", AnalysisController.missingModels.join(", "))
    }

    footer: QQC2.ToolBar {
        visible: AnalysisController.running
        contentItem: RowLayout {
            QQC2.ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, AnalysisController.progressTotal)
                value: AnalysisController.progressDone
                indeterminate: AnalysisController.progressTotal === 0
            }
            QQC2.Label { text: i18n("%1 of %2", AnalysisController.progressDone, AnalysisController.progressTotal) }
        }
    }
}
