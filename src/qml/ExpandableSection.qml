import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// Header with arrow that shows or hides its content.
ColumnLayout {
    id: section

    property string title
    property bool expanded: true
    default property alias content: body.data

    signal toggled(bool expanded)

    spacing: 0

    QQC2.ItemDelegate {
        Layout.fillWidth: true
        text: section.title
        font.bold: true
        icon.name: section.expanded ? "arrow-down" : "arrow-right"
        onClicked: {
            section.expanded = !section.expanded;
            section.toggled(section.expanded);
        }
    }
    ColumnLayout {
        id: body
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        visible: section.expanded
    }
}
