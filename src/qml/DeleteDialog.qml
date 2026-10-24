import QtQuick
import org.kde.kirigami as Kirigami

// Confirms moving media to the trash, or (permanent) deleting files that cannot be trashed.
Kirigami.PromptDialog {
    id: dialog

    property var ids: []
    property bool permanent: false
    signal confirmed(var ids)

    title: permanent ? i18n("Delete permanently?") : i18n("Move to trash?")
    subtitle: permanent
        ? i18np("The trash is not available for this file. Delete %1 item permanently? This cannot be undone.",
                "The trash is not available for these files. Delete %1 items permanently? This cannot be undone.", ids.length)
        : i18np("Move %1 item to the trash?", "Move %1 items to the trash?", ids.length)
    standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
    onAccepted: confirmed(ids)
}
