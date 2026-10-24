import QtQuick
import org.kde.kirigami as Kirigami

// Delete for pictures that are (also) in Nextcloud. kind 1: only in the cloud (permanent, no trash of our own, the server
// keeps its own trash); kind 2: local + cloud, the user chooses what goes.
Kirigami.PromptDialog {
    id: dialog

    property var ids: []
    property int kind: 1
    // 0 = local only, 1 = cloud only, 2 = both
    signal chosen(int scope)

    title: kind === 1 ? i18n("Delete from Nextcloud?") : i18n("What should be deleted?")
    subtitle: kind === 1
        ? i18np("Delete %1 item from Nextcloud? It stays in the server's own trash for a while, but galgal cannot restore it.",
                "Delete %1 items from Nextcloud? They stay in the server's own trash for a while, but galgal cannot restore them.", ids.length)
        : i18n("These pictures exist on this computer and in Nextcloud. If the Nextcloud desktop client syncs them, it carries a deletion over to the other side.")
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: [
        Kirigami.Action {
            text: i18n("Delete from Nextcloud")
            icon.name: "edit-delete"
            visible: dialog.kind === 1
            onTriggered: { dialog.chosen(2); dialog.close(); } // every row gets what fits it (cloud-only: the cloud copy)
        },
        Kirigami.Action {
            text: i18n("This computer only")
            visible: dialog.kind === 2
            onTriggered: { dialog.chosen(0); dialog.close(); }
        },
        Kirigami.Action {
            text: i18n("Nextcloud only")
            visible: dialog.kind === 2
            onTriggered: { dialog.chosen(1); dialog.close(); }
        },
        Kirigami.Action {
            text: i18n("Both")
            icon.name: "edit-delete"
            visible: dialog.kind === 2
            onTriggered: { dialog.chosen(2); dialog.close(); }
        }
    ]
}
