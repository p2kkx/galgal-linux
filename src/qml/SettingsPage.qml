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
