import QtQuick
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Pictures that exist only on this computer: other devices could not see them in the album.
Kirigami.PromptDialog {
    id: dialog

    property double albumId: 0
    property var ids: []

    title: i18n("Picture only on this computer")
    subtitle: i18np("This picture is only on this device, other devices will not see it in the album. Upload it to Nextcloud?",
                    "These pictures are only on this device, other devices will not see them in the album. Upload them to Nextcloud?", ids.length)
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: [
        Kirigami.Action {
            text: i18n("Upload")
            icon.name: "cloud-upload"
            enabled: NextcloudController.connected
            onTriggered: { AlbumController.decideLocalOnly(dialog.albumId, dialog.ids, true); dialog.close(); }
        },
        Kirigami.Action {
            text: i18n("Only here")
            icon.name: "computer"
            onTriggered: { AlbumController.decideLocalOnly(dialog.albumId, dialog.ids, false); dialog.close(); }
        }
    ]
}
