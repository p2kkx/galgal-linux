import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.galgal.linux

FormCard.FormCardPage {
    title: i18n("Settings")

    FormCard.FormHeader {
        title: i18n("Library folders")
    }
    FormCard.FormCard {
        Repeater {
            model: Settings.libraryFolders
            delegate: FormCard.AbstractFormDelegate {
                required property string modelData
                contentItem: RowLayout {
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: modelData
                        elide: Text.ElideMiddle
                    }
                    QQC2.ToolButton {
                        icon.name: "list-remove"
                        text: i18n("Remove")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: {
                            const l = Settings.libraryFolders.filter(f => f !== modelData);
                            Settings.libraryFolders = l;
                            Settings.save();
                        }
                    }
                }
            }
        }
        FormCard.FormButtonDelegate {
            text: i18n("Add folder…")
            icon.name: "list-add"
            onClicked: folderDialog.open()
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Hide hidden folders")
            checked: Settings.hideHiddenFolders
            onToggled: {
                Settings.hideHiddenFolders = checked;
                Settings.save();
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Nextcloud")
    }
    FormCard.FormCard {
        FormCard.FormTextFieldDelegate {
            id: ncServerField
            label: i18n("Server address")
            text: NextcloudController.server
            placeholderText: "cloud.example.org"
            enabled: !NextcloudController.connected && !NextcloudController.loginRunning
        }
        FormCard.FormButtonDelegate {
            text: NextcloudController.loginRunning ? i18n("Cancel login") : i18n("Connect")
            description: NextcloudController.loginRunning ? i18n("Finish the login in your browser …") : ""
            icon.name: NextcloudController.loginRunning ? "dialog-cancel" : "network-connect"
            visible: !NextcloudController.connected
            onClicked: NextcloudController.loginRunning ? NextcloudController.cancelLogin() : NextcloudController.login(ncServerField.text)
        }
        FormCard.FormTextDelegate {
            text: i18n("Status")
            description: NextcloudController.status
        }
        FormCard.FormButtonDelegate {
            text: i18n("Disconnect")
            description: i18n("Removes the saved login and the Nextcloud pictures from the gallery.")
            icon.name: "network-disconnect"
            visible: NextcloudController.connected
            onClicked: NextcloudController.disconnectAccount()
        }
        FormCard.FormButtonDelegate {
            text: i18n("Download folder")
            description: NextcloudController.downloadFolder !== "" ? NextcloudController.downloadFolder : i18n("Downloads")
            icon.name: "folder-download"
            onClicked: downloadFolderDialog.open()
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Keep thumbnails permanently")
            description: i18n("Otherwise they are kept in the cache, which may be cleaned.")
            checked: NextcloudController.keepThumbnails
            onToggled: {
                NextcloudController.keepThumbnails = checked;
                Settings.ncStoreThumbnails = checked;
                Settings.save();
            }
        }
        FormCard.FormButtonDelegate {
            text: i18n("Clear thumbnails")
            description: i18n("%1 MB used", Math.round(NextcloudController.thumbnailBytes / 1048576))
            icon.name: "edit-clear-all"
            onClicked: NextcloudController.clearThumbnails()
        }
    }

    FormCard.FormHeader {
        title: i18n("Albums")
    }
    FormCard.FormCard {
        FormCard.FormTextFieldDelegate {
            label: i18n("Album files folder in Nextcloud")
            text: Settings.collectionsFolder
            onEditingFinished: { Settings.collectionsFolder = text; Settings.save(); }
        }
        FormCard.FormTextFieldDelegate {
            label: i18n("Upload folder in Nextcloud")
            text: Settings.uploadsFolder
            onEditingFinished: { Settings.uploadsFolder = text; Settings.save(); }
        }
        FormCard.FormTextDelegate {
            text: i18n("Album sync")
            description: AlbumController.syncStatus
        }
    }

    FormCard.FormHeader {
        title: i18n("Folders")
    }
    FormCard.FormCard {
        FormCard.FormButtonDelegate {
            text: i18n("Camera folder")
            description: Settings.cameraFolder !== "" ? Settings.cameraFolder : i18n("Not chosen")
            icon.name: "camera-photo"
            onClicked: cameraFolderDialog.open()
        }
        FormCard.FormTextDelegate {
            text: i18n("Hidden folders")
            description: Settings.excludedFolders.length > 0
                ? i18np("%1 folder is hidden from the gallery. Change this in the folder tree.", "%1 folders are hidden from the gallery. Change this in the folder tree.", Settings.excludedFolders.length)
                : i18n("Hide folders in the folder tree. Their favorites and tags are kept.")
        }
    }

    FormCard.FormHeader {
        title: i18n("Tags")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Write tags into the image files")
            description: i18n("Tags are stored as XMP (dc:subject) so other programs and the phone app see them.")
            checked: Settings.writeTagsToFiles
            onToggled: {
                Settings.writeTagsToFiles = checked;
                Settings.save();
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Analysis")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Recognise faces")
            description: AnalysisController.facesAvailable ? i18n("Groups the people in your pictures. Nothing leaves this computer.") : i18n("Not available: face models missing")
            enabled: AnalysisController.facesAvailable
            checked: Settings.mlFaces
            onToggled: { Settings.mlFaces = checked; Settings.save(); }
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Suggest tags automatically")
            description: AnalysisController.tagsAvailable ? i18n("Adds automatic tags with a confidence value.") : i18n("Not available: classifier model missing")
            enabled: AnalysisController.tagsAvailable
            checked: Settings.mlTags
            onToggled: { Settings.mlTags = checked; Settings.save(); }
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Recognise text in pictures")
            description: AnalysisController.ocrAvailable ? i18n("Makes the text in pictures searchable.") : i18n("Not available: Tesseract or its language data missing")
            enabled: AnalysisController.ocrAvailable
            checked: Settings.mlOcr
            onToggled: { Settings.mlOcr = checked; Settings.save(); }
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Only on mains power")
            checked: Settings.analysisOnlyOnAc
            onToggled: { Settings.analysisOnlyOnAc = checked; Settings.save(); }
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Only on unmetered connections")
            checked: Settings.analysisOnlyUnmetered
            onToggled: { Settings.analysisOnlyUnmetered = checked; Settings.save(); }
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Analyse in the background")
            description: AnalysisController.serviceInstalled
                ? (AnalysisController.serviceLastResult !== "" ? i18n("Last run: %1 (%2)", AnalysisController.serviceLastRun, AnalysisController.serviceLastResult) : i18n("Has not run yet"))
                : i18n("Runs at low priority while you do other things (systemd user timer).")
            checked: AnalysisController.serviceEnabled
            onToggled: {
                const ok = AnalysisController.setServiceEnabled(checked, Settings.analysisIntervalMinutes);
                Settings.backgroundAnalysis = checked && ok;
                Settings.save();
                if (!ok) {
                    applicationWindow().showPassiveNotification(i18n("The background service could not be changed."));
                }
            }
        }
        FormCard.FormSpinBoxDelegate {
            label: i18n("Run every (minutes)")
            from: 15
            to: 1440
            stepSize: 15
            value: Settings.analysisIntervalMinutes
            onValueChanged: {
                if (value !== Settings.analysisIntervalMinutes) {
                    Settings.analysisIntervalMinutes = value;
                    Settings.save();
                    if (AnalysisController.serviceEnabled) {
                        AnalysisController.setServiceEnabled(true, value);
                    }
                }
            }
        }
        FormCard.FormButtonDelegate {
            text: AnalysisController.running ? i18n("Stop analysis") : i18n("Analyse now")
            description: AnalysisController.running ? i18n("%1 of %2", AnalysisController.progressDone, AnalysisController.progressTotal) : ""
            icon.name: AnalysisController.running ? "process-stop" : "system-run"
            onClicked: {
                if (AnalysisController.running) {
                    AnalysisController.stop();
                } else {
                    AnalysisController.setRunOptions(Settings.mlFaces, Settings.mlTags, Settings.mlOcr, Settings.mlLargeModel, Settings.analysisOnlyOnAc, Settings.analysisOnlyUnmetered);
                    AnalysisController.start();
                }
            }
        }
        FormCard.FormButtonDelegate {
            text: i18n("Write results into the files now…")
            description: i18n("Automatic tags and face names go into the image files so other programs see them.")
            icon.name: "document-save"
            enabled: !AnalysisController.running
            onClicked: writeNowDialog.open()
        }
        FormCard.FormButtonDelegate {
            text: SearchController.indexing ? i18n("Rebuilding the search index…") : i18n("Rebuild the search index")
            icon.name: "view-refresh"
            enabled: !SearchController.indexing
            onClicked: SearchController.rebuild()
        }
        FormCard.FormTextDelegate {
            visible: AnalysisController.missingModels.length > 0
            text: i18n("Missing models in %1: %2", AnalysisController.modelDir, AnalysisController.missingModels.join(", "))
        }
    }

    Kirigami.PromptDialog {
        id: writeNowDialog
        title: i18n("Write results into the files?")
        subtitle: i18n("This changes the image files (the XMP part only; the pictures and their dates stay as they are). Only pictures with automatic tags or named people are touched.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action {
                text: i18n("Write")
                icon.name: "document-save"
                onTriggered: { AnalysisController.writeMetadataNow(true, true); writeNowDialog.close(); }
            }
        ]
    }
    Connections {
        target: AnalysisController
        function onWriteFinished(written, skipped, failed) {
            applicationWindow().showPassiveNotification(i18n("Written: %1, skipped: %2, failed: %3", written, skipped, failed));
        }
        function onRunFinished(outcome, processed, skipped, failed) {
            if (outcome === "busy") {
                applicationWindow().showPassiveNotification(i18n("Another analysis is already running."));
            } else if (outcome === "unavailable") {
                applicationWindow().showPassiveNotification(i18n("No analysis step is available. See the missing models below."));
            } else {
                applicationWindow().showPassiveNotification(i18n("Analysis finished: %1 pictures, %2 skipped, %3 failed", processed, skipped, failed));
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Surprises")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Little surprises")
            description: i18n("Lucky wheel (triple click on the title), day film (double click on a date), shake pile (↑ ↑ ↓ ↓ ← → ← → B A).")
            checked: EasterEggController.enabled
            onToggled: { Settings.easterEggs = checked; Settings.save(); EasterEggController.enabled = checked; }
        }
    }

    FormCard.FormHeader {
        title: i18n("Kids mode")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Offer kids mode in the menu")
            description: i18n("Shows the pictures fullscreen without any actions. You leave it with Ctrl+Alt+K and a confirmation.")
            checked: KidsModeController.enabled
            onToggled: { Settings.kidsModeEnabled = checked; Settings.save(); KidsModeController.enabled = checked; }
        }
    }

    FormCard.FormHeader {
        title: i18n("Appearance")
    }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            text: i18n("Theme")
            model: [i18n("System"), i18n("Light"), i18n("Dark")]
            currentIndex: Settings.themeMode
            onActivated: index => {
                Settings.themeMode = index;
                Settings.save();
            }
        }
        FormCard.FormSwitchDelegate {
            text: i18n("Logarithmic time-jump marks")
            checked: Settings.logarithmicJumpMarks
            onToggled: {
                Settings.logarithmicJumpMarks = checked;
                Settings.save();
            }
        }
    }

    FolderDialog {
        id: downloadFolderDialog
        title: i18n("Choose download folder")
        onAccepted: {
            const path = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""));
            NextcloudController.downloadFolder = path;
            Settings.ncDownloadFolder = path;
            Settings.save();
        }
    }

    Connections {
        target: NextcloudController
        function onLoginFailed(message) { applicationWindow().showPassiveNotification(message); }
    }

    FolderDialog {
        id: cameraFolderDialog
        title: i18n("Choose camera folder")
        onAccepted: {
            Settings.cameraFolder = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""));
            Settings.save();
        }
    }

    FolderDialog {
        id: folderDialog
        title: i18n("Add library folder")
        onAccepted: {
            const path = selectedFolder.toString().replace(/^file:\/\//, "");
            const decoded = decodeURIComponent(path);
            if (!Settings.libraryFolders.includes(decoded)) {
                Settings.libraryFolders = Settings.libraryFolders.concat([decoded]);
                Settings.save();
            }
        }
    }
}
