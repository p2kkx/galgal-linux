import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Endless shuffled slideshow (result of the lucky wheel): no picture twice until all were seen.
Rectangle {
    id: root

    property double currentId: 0
    signal closed
    signal showInGrid(double mediaId)

    function begin(ids: var, first: double): void {
        EasterEggController.startShuffle(ids);
        currentId = first;
        visible = true;
        forceActiveFocus();
    }
    function advance(): void {
        const id = EasterEggController.nextShuffled();
        if (id > 0) {
            currentId = id;
        }
    }

    anchors.fill: parent
    visible: false
    color: "black"
    focus: visible
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) {
            root.visible = false; root.closed();
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Space) {
            root.advance();
        }
    }

    Image {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        source: root.currentId > 0 ? "image://viewer/" + root.currentId : ""
    }
    MouseArea {
        anchors.fill: parent
        onClicked: root.advance()
    }
    Row {
        anchors { top: parent.top; right: parent.right; margins: Kirigami.Units.largeSpacing }
        spacing: Kirigami.Units.smallSpacing
        QQC2.Button {
            text: i18n("Show in grid")
            icon.name: "view-list-icons"
            onClicked: { root.visible = false; root.showInGrid(root.currentId); }
        }
        QQC2.Button {
            text: i18n("Close")
            icon.name: "window-close"
            onClicked: { root.visible = false; root.closed(); }
        }
    }
}
