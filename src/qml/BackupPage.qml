import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Folder pairs: local folder → Nextcloud folder. Only uploads; nothing on the server is ever changed or deleted.
Kirigami.ScrollablePage {
    id: page

    title: i18n("Backup")

    property var pairs: BackupController.pairs()
    property double editId: 0
    property string editError: ""
    Connections {
        target: BackupController
        function onPairsChanged() { page.pairs = BackupController.pairs(); }
        function onRunFinished(outcome, uploaded, skipped, failed) {
            const msg = {
                "done": i18n("Backup finished: %1 uploaded, %2 unchanged, %3 failed", uploaded, skipped, failed),
                "busy": i18n("Another backup is already running."),
                "unauthorized": i18n("Nextcloud is not connected or rejected the login. Please connect in the settings."),
                "offline": i18n("Nextcloud cannot be reached. The backup continues next time."),
                "paused": i18n("The backup waits for mains power or an unmetered connection."),
                "nothing": i18n("There are no backup pairs yet."),
                "cancelled": i18n("The backup was stopped.")
            }[outcome];
            applicationWindow().showPassiveNotification(msg ?? outcome);
        }
    }

    actions: [
        Kirigami.Action {
            text: BackupController.running ? i18n("Stop") : i18n("Back up now")
            icon.name: BackupController.running ? "process-stop" : "folder-sync"
            onTriggered: {
                if (BackupController.running) {
                    BackupController.stop();
                } else {
                    BackupController.setConditions(Settings.backupOnlyOnAc, false);
                    BackupController.runNow();
                }
            }
        },
        Kirigami.Action {
            text: i18n("Add pair")
            icon.name: "list-add"
            onTriggered: page.openEditor(0, {localPath: "", remotePath: "", includeSub: true, unmeteredOnly: true, skipHidden: true, excludedExt: ""})
        },
        Kirigami.Action {
            text: i18n("Log")
            icon.name: "view-list-text"
            onTriggered: { logList.model = BackupController.log(); logDialog.open(); }
        }
    ]

    function openEditor(id: double, p: var): void {
        editId = id;
        editError = "";
        localField.text = p.localPath;
        remoteField.text = p.remotePath;
        subBox.checked = p.includeSub;
        unmeteredBox.checked = p.unmeteredOnly;
        hiddenBox.checked = p.skipHidden;
        extField.text = p.excludedExt;
        editDialog.open();
    }

    function lastSyncText(ms: double): string {
        return ms > 0 ? i18n("Last backup: %1", Qt.formatDateTime(new Date(ms), Qt.DefaultLocaleShortDate)) : i18n("Never backed up");
    }

    ListView {
        id: list
        model: page.pairs
        spacing: Kirigami.Units.smallSpacing

        header: ColumnLayout {
            width: list.width
            QQC2.Switch {
                text: i18n("Back up in the background")
                checked: BackupController.serviceEnabled
                onToggled: {
                    const ok = BackupController.setServiceEnabled(checked, Settings.backupIntervalMinutes);
                    Settings.backupBackground = checked && ok;
                    Settings.save();
                    if (!ok) {
                        applicationWindow().showPassiveNotification(i18n("The background service could not be changed."));
                    }
                }
            }
            QQC2.Label {
                visible: BackupController.serviceInstalled && BackupController.serviceLastResult !== ""
                text: i18n("Last background run: %1 (%2)", BackupController.serviceLastRun, BackupController.serviceLastResult)
                opacity: 0.7
            }
            RowLayout {
                QQC2.Label { text: i18n("Every (hours)") }
                QQC2.SpinBox {
                    from: 1
                    to: 168
                    value: Settings.backupIntervalMinutes / 60
                    onValueModified: {
                        Settings.backupIntervalMinutes = value * 60;
                        Settings.save();
                        if (BackupController.serviceEnabled) {
                            BackupController.setServiceEnabled(true, value * 60);
                        }
                    }
                }
                QQC2.CheckBox {
                    text: i18n("Only on mains power")
                    checked: Settings.backupOnlyOnAc
                    onToggled: { Settings.backupOnlyOnAc = checked; Settings.save(); }
                }
            }
        }

        delegate: Kirigami.AbstractCard {
            id: card
            required property var modelData
            width: list.width
            contentItem: RowLayout {
                ColumnLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: card.modelData.localPath + "  →  " + card.modelData.remotePath; font.bold: true; elide: Text.ElideMiddle; Layout.fillWidth: true }
                    QQC2.Label { text: page.lastSyncText(card.modelData.lastSyncMs); opacity: 0.7 }
                }
                QQC2.ToolButton {
                    icon.name: "document-edit"
                    text: i18n("Edit")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.openEditor(card.modelData.id, card.modelData)
                }
                QQC2.ToolButton {
                    icon.name: "edit-delete"
                    text: i18n("Remove")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: BackupController.removePair(card.modelData.id)
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            text: i18n("No backup pairs yet")
            explanation: i18n("A pair uploads a folder of this computer to a folder in Nextcloud. Nothing on the server is ever changed or deleted.")
        }
    }

    Kirigami.Dialog {
        id: editDialog
        title: page.editId > 0 ? i18n("Edit backup pair") : i18n("New backup pair")
        standardButtons: Kirigami.Dialog.Save | Kirigami.Dialog.Cancel
        preferredWidth: Kirigami.Units.gridUnit * 30
        onAccepted: {
            const options = {includeSub: subBox.checked, unmeteredOnly: unmeteredBox.checked, skipHidden: hiddenBox.checked, excludedExt: extField.text};
            const err = page.editId > 0 ? BackupController.updatePair(page.editId, localField.text, remoteField.text, options)
                                        : BackupController.addPair(localField.text, remoteField.text, options);
            if (err !== "") {
                applicationWindow().showPassiveNotification(err);
            }
        }
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label { text: i18n("Local folder") }
            RowLayout {
                QQC2.TextField { id: localField; Layout.fillWidth: true }
                QQC2.Button { text: i18n("Choose…"); onClicked: folderDialog.open() }
            }
            QQC2.Label { text: i18n("Folder in Nextcloud (created if missing)") }
            QQC2.TextField { id: remoteField; Layout.fillWidth: true; placeholderText: i18n("/Backup/Photos") }
            QQC2.CheckBox { id: subBox; text: i18n("Include subfolders") }
            QQC2.CheckBox { id: unmeteredBox; text: i18n("Only on unmetered connections") }
            QQC2.CheckBox { id: hiddenBox; text: i18n("Skip hidden files and folders") }
            QQC2.Label { text: i18n("Skip these file types (separated by “;”)") }
            QQC2.TextField { id: extField; Layout.fillWidth: true; placeholderText: i18n("tmp; log") }
        }
    }

    FolderDialog {
        id: folderDialog
        title: i18n("Choose the folder to back up")
        onAccepted: localField.text = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""))
    }

    Kirigami.Dialog {
        id: logDialog
        title: i18n("Backup log")
        preferredWidth: Kirigami.Units.gridUnit * 40
        preferredHeight: Kirigami.Units.gridUnit * 24
        standardButtons: Kirigami.Dialog.Close
        ListView {
            id: logList
            implicitHeight: Kirigami.Units.gridUnit * 18
            clip: true
            delegate: QQC2.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                contentItem: ColumnLayout {
                    spacing: 0
                    QQC2.Label { Layout.fillWidth: true; text: (modelData.ok ? "✓ " : "✗ ") + modelData.file; elide: Text.ElideMiddle }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: Qt.formatDateTime(new Date(modelData.time), Qt.DefaultLocaleShortDate) + (modelData.ok ? "  " + modelData.remotePath : "  " + modelData.message)
                        opacity: 0.7
                        font: Kirigami.Theme.smallFont
                        elide: Text.ElideMiddle
                    }
                }
            }
        }
    }
}
