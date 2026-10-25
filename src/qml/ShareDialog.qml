import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// "Share…": warns when the files carry tags, people or a location, then shows the KDE share menu.
Kirigami.Dialog {
    id: dialog

    property var shareData: ({})
    property bool waiting: false // only the dialog that asked reacts (the viewer sits on top of a gallery with its own dialog)

    function shareIds(ids: var): void {
        if (!ShareController.available) {
            applicationWindow().showPassiveNotification(i18n("Sharing is not available: the KDE Purpose module is not installed."));
            return;
        }
        waiting = true;
        ShareController.prepare(ids);
    }

    title: i18n("Share")
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.Close

    Connections {
        target: ShareController
        function onPrepared(r) {
            if (!dialog.waiting) {
                return;
            }
            dialog.waiting = false;
            if (r.urls.length === 0) {
                applicationWindow().showPassiveNotification(i18n("There is no file to share."));
                return;
            }
            dialog.shareData = r;
            dialog.open();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: dialog.shareData.hasMetadata ?? false
            type: Kirigami.MessageType.Warning
            text: i18n("These files contain tags, names of people or a location. Whoever receives them can read this.")
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: (dialog.shareData.missing ?? 0) > 0
            type: Kirigami.MessageType.Information
            text: i18np("%1 picture cannot be shared (not available).", "%1 pictures cannot be shared (not available).", dialog.shareData.missing ?? 0)
        }
        Loader {
            id: purposeLoader
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 12
            active: dialog.opened && ShareController.available
            source: "PurposeView.qml"
            onLoaded: {
                item.inputData = {urls: dialog.shareData.urls, mimeType: dialog.shareData.mimeType};
                item.done.connect(message => {
                    dialog.close();
                    if (message !== "") {
                        applicationWindow().showPassiveNotification(message);
                    }
                });
            }
        }
    }
}
