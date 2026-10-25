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
            title: i18n("Nextcloud")
        }
        SettingsCard {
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
        SettingsCard {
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
    }
}
