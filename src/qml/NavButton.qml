import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// One entry of the side bar or the settings list: big icon, label, rounded highlight.
QQC2.ItemDelegate {
    id: button

    property string iconName
    property bool selected: false
    property int iconSize: Kirigami.Units.iconSizes.large // 32 px

    Layout.fillWidth: true
    implicitHeight: Math.max(iconSize + Kirigami.Units.largeSpacing, Kirigami.Units.gridUnit * 2.6)
    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.largeSpacing
    hoverEnabled: true

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Icon {
            source: button.iconName
            Layout.preferredWidth: button.iconSize
            Layout.preferredHeight: button.iconSize
            color: button.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        }
        QQC2.Label {
            Layout.fillWidth: true
            text: button.text
            elide: Text.ElideRight
            font.bold: button.selected
            color: button.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        }
    }
    background: Rectangle {
        radius: DesignController.custom ? DesignController.radius : Kirigami.Units.smallSpacing
        color: button.selected ? Qt.alpha(Kirigami.Theme.highlightColor, 0.16) : button.hovered ? Qt.alpha(Kirigami.Theme.textColor, 0.07) : "transparent"
    }
}
