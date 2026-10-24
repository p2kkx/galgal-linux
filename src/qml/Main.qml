import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.galgal.linux

Kirigami.ApplicationWindow {
    id: root

    title: i18n("galgal")
    width: Kirigami.Units.gridUnit * 60
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 20

    property string currentPage: "gallery"

    function show(page: string, component: var): void {
        if (currentPage === page) {
            return;
        }
        currentPage = page;
        pageStack.clear();
        pageStack.push(component);
    }

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: false
        modal: root.width < 900
        collapsible: false
        actions: [
            Kirigami.Action {
                text: i18n("Gallery")
                icon.name: "view-list-icons"
                checked: root.currentPage === "gallery"
                onTriggered: root.show("gallery", galleryPage)
            },
            Kirigami.Action {
                text: i18n("Favorites")
                icon.name: "bookmark-new"
                checked: root.currentPage === "favorites"
                onTriggered: root.show("favorites", favoritesPage)
            },
            Kirigami.Action {
                text: i18n("Trash")
                icon.name: "user-trash"
                checked: root.currentPage === "trash"
                onTriggered: root.show("trash", placeholderPage)
            },
            Kirigami.Action {
                text: i18n("Settings")
                icon.name: "configure"
                checked: root.currentPage === "settings"
                onTriggered: root.show("settings", settingsPage)
            }
        ]
    }

    Component {
        id: placeholderPage
        Kirigami.Page {
            title: i18n("galgal")
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                text: i18n("Nothing here yet")
            }
        }
    }

    Component {
        id: galleryPage
        GalleryPage {}
    }

    Component {
        id: favoritesPage
        FavoritesPage {}
    }

    Component {
        id: settingsPage
        SettingsPage {}
    }

    Component.onCompleted: pageStack.push(galleryPage)
}
