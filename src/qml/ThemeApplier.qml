import QtQuick
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Puts the colours of the chosen modern look onto `target` (and everything inside it). With the System look
// nothing is touched: the desktop theme decides.
QtObject {
    id: applier

    required property Item target
    property bool card: false // a card surface: lifted from the page background
    readonly property bool on: DesignController.custom
    readonly property var theme: target.Kirigami.Theme

    function c(role: string): color {
        DesignController.style; // a change of the look re-evaluates every binding that asks for a colour
        return DesignController.color(role);
    }

    property list<QtObject> bindings: [
        Binding { target: applier.theme; property: "inherit"; value: false; when: applier.on },
        Binding { target: applier.theme; property: "backgroundColor"; value: applier.c(applier.card ? "card" : "background"); when: applier.on },
        Binding { target: applier.theme; property: "alternateBackgroundColor"; value: applier.c(applier.card ? "background" : "alternateBackground"); when: applier.on },
        Binding { target: applier.theme; property: "textColor"; value: applier.c("text"); when: applier.on },
        Binding { target: applier.theme; property: "disabledTextColor"; value: applier.c("disabledText"); when: applier.on },
        Binding { target: applier.theme; property: "highlightColor"; value: applier.c("highlight"); when: applier.on },
        Binding { target: applier.theme; property: "highlightedTextColor"; value: applier.c("highlightedText"); when: applier.on },
        Binding { target: applier.theme; property: "focusColor"; value: applier.c("highlight"); when: applier.on },
        Binding { target: applier.theme; property: "hoverColor"; value: applier.c("highlight"); when: applier.on },
        Binding { target: applier.theme; property: "linkColor"; value: applier.c("link"); when: applier.on },
        Binding { target: applier.theme; property: "positiveTextColor"; value: applier.c("positive"); when: applier.on },
        Binding { target: applier.theme; property: "negativeTextColor"; value: applier.c("negative"); when: applier.on },
        Binding { target: applier.theme; property: "neutralTextColor"; value: applier.c("neutral"); when: applier.on }
    ]
}
