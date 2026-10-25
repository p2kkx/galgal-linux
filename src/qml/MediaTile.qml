import QtQuick
import org.kde.kirigami as Kirigami
import org.galgal.linux

// One grid cell: thumbnail, video badge, favorite star and selection frame.
Item {
    id: tile

    required property int mediaId
    required property int mediaType
    required property var durationMs
    required property bool favorite
    required property bool selected
    required property int orientation
    required property var stamp
    required property int source

    signal clicked(int modifiers)

    readonly property real gap: 1

    function formatDuration(ms: real): string {
        const total = Math.round(ms / 1000);
        const m = Math.floor(total / 60);
        const s = total % 60;
        return m + ":" + (s < 10 ? "0" : "") + s;
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: tile.gap
        color: Kirigami.Theme.alternateBackgroundColor
        clip: true

        Image {
            id: thumb
            anchors.fill: parent
            anchors.margins: tile.selected ? parent.width * 0.06 : 0
            source: "image://thumb/" + tile.mediaId + "?o=" + tile.orientation + "&m=" + tile.stamp
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectCrop
            sourceSize.width: Math.ceil(tile.width * Screen.devicePixelRatio)
            sourceSize.height: Math.ceil(tile.height * Screen.devicePixelRatio)
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 150 } }
            Behavior on anchors.margins { NumberAnimation { duration: 80 } }
        }

        Rectangle {
            visible: tile.mediaType === 1
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: Kirigami.Units.smallSpacing
            radius: DesignController.custom ? DesignController.radius / 2 : Kirigami.Units.smallSpacing
            color: "#99000000"
            width: badge.implicitWidth + Kirigami.Units.largeSpacing
            height: badge.implicitHeight + Kirigami.Units.smallSpacing
            Row {
                id: badge
                anchors.centerIn: parent
                spacing: Kirigami.Units.smallSpacing / 2
                Kirigami.Icon {
                    source: "media-playback-start"
                    color: "white"
                    width: Kirigami.Units.iconSizes.small
                    height: width
                }
                Text {
                    text: tile.formatDuration(tile.durationMs)
                    color: "white"
                    font.pixelSize: Kirigami.Theme.smallFont.pixelSize
                }
            }
        }

        // cloud badges: only in Nextcloud / local and in Nextcloud
        Kirigami.Icon {
            visible: tile.source !== 0
            source: tile.source === 1 ? "folder-cloud" : "emblem-checked"
            color: "white"
            width: Kirigami.Units.iconSizes.smallMedium
            height: width
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Kirigami.Units.smallSpacing
            Rectangle {
                z: -1
                anchors.fill: parent
                anchors.margins: -2
                radius: width / 2
                color: "#99000000"
            }
        }

        Kirigami.Icon {
            visible: tile.favorite
            source: "starred-symbolic"
            color: "#ffcc33"
            width: Kirigami.Units.iconSizes.smallMedium
            height: width
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Kirigami.Units.smallSpacing
        }

        Rectangle {
            visible: tile.selected
            anchors.fill: parent
            color: "transparent"
            border.width: 3
            border.color: Kirigami.Theme.highlightColor
        }
        Kirigami.Icon {
            visible: tile.selected
            source: "checkmark"
            color: Kirigami.Theme.highlightedTextColor
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: Kirigami.Units.smallSpacing
            width: Kirigami.Units.iconSizes.smallMedium
            height: width
            Rectangle {
                z: -1
                anchors.fill: parent
                anchors.margins: -2
                radius: width / 2
                color: Kirigami.Theme.highlightColor
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onClicked: mouse => tile.clicked(mouse.modifiers)
    }
}
