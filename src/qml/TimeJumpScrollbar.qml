import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Right-hand bar with one mark per month (years emphasised); click or drag jumps to that section.
Item {
    id: bar

    required property ListView view
    required property var marks // MediaGridModel.jumpMarks

    readonly property GridRowsModel rows: view.rowsModel
    readonly property real labelHeight: Kirigami.Units.gridUnit

    implicitWidth: Kirigami.Units.gridUnit * 3

    // Marks with pixel positions; labels that would overlap are dropped (years win).
    readonly property var placed: {
        const count = rows.count; // dependency: layout changes when sections collapse
        const n = marks.length;
        if (n === 0 || count === 0) {
            return [];
        }
        const usable = Math.max(1, height - labelHeight);
        const log = Settings.logarithmicJumpMarks && marks[0].anchorMs !== undefined && n > 1;
        const now = Date.now();
        const maxAge = log ? Math.log(1 + Math.max(1, (now - marks[n - 1].anchorMs) / 86400000)) : 1;
        const out = [];
        for (let i = 0; i < n; ++i) {
            const m = marks[i];
            const y = log ? Math.log(1 + Math.max(0, (now - m.anchorMs) / 86400000)) / maxAge * usable
                          : rows.layoutRowForSection(m.section) / count * usable;
            out.push({label: m.label, isYear: m.isYear, section: m.section, y: y, shown: true});
        }
        // years first claim their space, then months fill in
        const taken = [];
        const fits = y => taken.every(t => Math.abs(t - y) >= labelHeight);
        for (const pass of [true, false]) {
            for (const o of out) {
                if (o.isYear !== pass) {
                    continue;
                }
                o.shown = fits(o.y);
                if (o.shown) {
                    taken.push(o.y);
                }
            }
        }
        return out;
    }

    function jumpTo(y: real): void {
        let best = null;
        for (const o of placed) {
            if (best === null || Math.abs(o.y - (y - labelHeight / 2)) < Math.abs(best.y - (y - labelHeight / 2))) {
                best = o;
            }
        }
        if (best) {
            view.positionViewAtIndex(rows.layoutRowForSection(best.section), ListView.Beginning);
            bubble.text = best.label;
            bubble.y = best.y;
        }
    }

    Repeater {
        model: bar.placed
        delegate: QQC2.Label {
            required property var modelData
            visible: modelData.shown
            x: bar.width - width - Kirigami.Units.smallSpacing
            y: modelData.y
            height: bar.labelHeight
            text: modelData.label
            font.bold: modelData.isYear
            font.pixelSize: modelData.isYear ? Kirigami.Theme.defaultFont.pixelSize : Kirigami.Theme.smallFont.pixelSize
            opacity: modelData.isYear ? 1.0 : 0.65
        }
    }

    // current position
    Rectangle {
        visible: bar.view.contentHeight > bar.view.height
        x: 0
        width: 3
        radius: 1.5
        color: Kirigami.Theme.highlightColor
        y: bar.view.contentY / Math.max(1, bar.view.contentHeight) * bar.height
        height: Math.max(8, bar.view.height / Math.max(1, bar.view.contentHeight) * bar.height)
    }

    QQC2.Label {
        id: bubble
        visible: area.pressed
        x: -width - Kirigami.Units.largeSpacing
        padding: Kirigami.Units.smallSpacing
        background: Rectangle {
            color: Kirigami.Theme.highlightColor
            radius: Kirigami.Units.smallSpacing
        }
        color: Kirigami.Theme.highlightedTextColor
        z: 5
    }

    MouseArea {
        id: area
        anchors.fill: parent
        onPressed: mouse => bar.jumpTo(mouse.y)
        onPositionChanged: mouse => bar.jumpTo(mouse.y)
    }
}
