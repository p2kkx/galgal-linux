import QtQuick
import org.kde.purpose as Purpose

// The KDE share menu. Loaded only when the module org.kde.purpose exists (ShareController.available).
Purpose.AlternativesView {
    id: view
    pluginType: "Export"
    signal done(string message)
    onFinished: (output, error, message) => view.done(error === 0 ? "" : message)
}
