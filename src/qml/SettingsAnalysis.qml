import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.galgal.linux

QQC2.ScrollView {
    id: root
    clip: true
    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

    ColumnLayout {
        width: root.width - Kirigami.Units.gridUnit * 1.2
        spacing: 0

        FormCard.FormHeader {
            title: i18n("Analysis")
        }
        SettingsCard {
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
    }
}
