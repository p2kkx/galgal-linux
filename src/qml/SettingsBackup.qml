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
            title: i18n("Backup")
        }
        SettingsCard {
            FormCard.FormSwitchDelegate {
                text: i18n("Back up in the background")
                description: i18n("Runs at low priority (systemd user timer). The pairs are set up on the Backup page.")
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
            FormCard.FormSpinBoxDelegate {
                label: i18n("Run every (hours)")
                from: 1
                to: 168
                value: Settings.backupIntervalMinutes / 60
                onValueChanged: {
                    if (value * 60 !== Settings.backupIntervalMinutes) {
                        Settings.backupIntervalMinutes = value * 60;
                        Settings.save();
                        if (BackupController.serviceEnabled) {
                            BackupController.setServiceEnabled(true, value * 60);
                        }
                    }
                }
            }
            FormCard.FormSwitchDelegate {
                text: i18n("Only on mains power")
                checked: Settings.backupOnlyOnAc
                onToggled: { Settings.backupOnlyOnAc = checked; Settings.save(); }
            }
        }

    }
}
