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
            title: i18n("Appearance")
        }
        SettingsCard {
            FormCard.FormComboBoxDelegate {
                text: i18n("Look")
                description: i18n("“System” follows your desktop. The modern looks bring their own colours and rounder shapes.")
                model: [i18n("System"), i18n("Modern light"), i18n("Modern dark")]
                currentIndex: DesignController.style
                onActivated: index => {
                    Settings.designStyle = index;
                    Settings.save();
                    DesignController.style = index;
                }
            }
            FormCard.FormComboBoxDelegate {
                enabled: DesignController.style === 0
                text: i18n("Colour scheme (System look)")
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

        FormCard.FormHeader {
            title: i18n("Surprises")
        }
        SettingsCard {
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
        SettingsCard {
            FormCard.FormSwitchDelegate {
                text: i18n("Offer kids mode in the menu")
                description: i18n("Shows the pictures fullscreen without any actions. You leave it with Ctrl+Alt+K and a confirmation.")
                checked: KidsModeController.enabled
                onToggled: { Settings.kidsModeEnabled = checked; Settings.save(); KidsModeController.enabled = checked; }
            }
        }
    }
}
