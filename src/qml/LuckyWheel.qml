import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Lucky wheel: seven pictures of the current view, spin, the one under the pointer wins.
Rectangle {
    id: root

    property var ids: []
    property bool spinning: false
    readonly property real sector: ids.length > 0 ? 360 / ids.length : 360
    signal picked(double mediaId)
    signal closed

    function open(all: var): void {
        ids = EasterEggController.pickRandom(all, 7);
        wheel.rotation = 0;
        visible = ids.length > 0;
    }

    anchors.fill: parent
    visible: false
    color: Qt.rgba(0, 0, 0, 0.8)
    MouseArea { anchors.fill: parent }

    readonly property real size: Math.min(width, height) * 0.8

    Item {
        id: wheel
        anchors.centerIn: parent
        width: root.size
        height: width
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Kirigami.Theme.backgroundColor
            border.width: 6
            border.color: Kirigami.Theme.highlightColor
        }
        Repeater {
            model: root.ids
            delegate: Item {
                id: slice
                required property int index
                required property double modelData
                width: wheel.width
                height: wheel.height
                rotation: index * root.sector
                // the picture sits on the upper rim of its sector
                Image {
                    width: wheel.width * 0.26
                    height: width
                    x: (parent.width - width) / 2
                    y: wheel.height * 0.04
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize: Qt.size(200, 200)
                    source: "image://thumb/" + slice.modelData
                    rotation: -(slice.rotation + wheel.rotation) // stays upright while the wheel turns
                }
            }
        }
        NumberAnimation on rotation {
            id: spin
            running: false
            duration: 3500 + Math.random() * 1500
            easing.type: Easing.OutCubic
            onFinished: {
                root.spinning = false;
                const angle = ((-wheel.rotation % 360) + 360) % 360; // the sector under the pointer at the top
                const index = Math.floor(((angle + root.sector / 2) % 360) / root.sector);
                root.visible = false;
                root.picked(root.ids[index]);
            }
        }
    }
    Kirigami.Icon { // pointer
        source: "go-down"
        width: Kirigami.Units.iconSizes.enormous / 2
        height: width
        anchors.horizontalCenter: parent.horizontalCenter
        y: wheel.y - height * 0.6
        color: Kirigami.Theme.highlightColor
    }
    Row {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; margins: Kirigami.Units.largeSpacing }
        spacing: Kirigami.Units.largeSpacing
        QQC2.Button {
            text: i18n("Spin")
            icon.name: "roll"
            enabled: !root.spinning
            onClicked: {
                root.spinning = true;
                spin.from = wheel.rotation;
                spin.to = wheel.rotation + 720 + Math.random() * 720;
                spin.restart();
            }
        }
        QQC2.Button {
            text: i18n("Close")
            icon.name: "window-close"
            onClicked: { root.visible = false; root.closed(); }
        }
    }
}
