import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtLocation
import QtPositioning
import org.kde.kirigami as Kirigami
import org.galgal.linux

// Pictures with a position as round markers; markers close together form a cluster with a count.
Kirigami.Page {
    id: page

    signal areaRequested(double south, double west, double north, double east)

    title: i18n("Map")
    padding: 0

    readonly property bool mapAvailable: Plugin.availableServiceProviders.indexOf("osm") >= 0
    property var clusters: []

    Timer {
        id: refreshTimer
        interval: 120
        onTriggered: page.refresh()
    }
    Timer {
        id: saveTimer
        interval: 800
        onTriggered: {
            if (mapLoader.item) {
                Settings.mapLat = mapLoader.item.center.latitude;
                Settings.mapLon = mapLoader.item.center.longitude;
                Settings.mapZoom = mapLoader.item.zoomLevel;
                Settings.save();
            }
        }
    }
    function refresh(): void {
        const map = mapLoader.item;
        if (!map || map.width === 0) {
            return;
        }
        const r = map.visibleRegion.boundingGeoRectangle();
        // zoomLevel of QtLocation = tile zoom: the clustering uses the same 256 px world
        clusters = MapController.clustersFor(r.bottomLeft.latitude, r.bottomLeft.longitude, r.topRight.latitude, r.topRight.longitude, map.zoomLevel);
    }
    Connections {
        target: GalleryController
        function onLibraryChanged() { refreshTimer.restart(); }
    }
    Connections {
        target: MapController
        function onLocationChanged() { refreshTimer.restart(); }
    }

    Plugin {
        id: osm
        name: "osm"
        PluginParameter { name: "osm.useragent"; value: "galgal-linux" }
    }

    Loader {
        id: mapLoader
        anchors.fill: parent
        active: page.mapAvailable
        sourceComponent: Map {
            id: map
            plugin: osm
            center: QtPositioning.coordinate(Settings.mapLat, Settings.mapLon)
            zoomLevel: Settings.mapZoom
            minimumZoomLevel: 2
            maximumZoomLevel: 19
            onCenterChanged: { refreshTimer.restart(); saveTimer.restart(); }
            onZoomLevelChanged: { refreshTimer.restart(); saveTimer.restart(); }
            onWidthChanged: refreshTimer.restart()
            onHeightChanged: refreshTimer.restart()
            Component.onCompleted: refreshTimer.restart()

            MapItemView {
                model: page.clusters
                delegate: MapQuickItem {
                    id: marker
                    required property var modelData
                    coordinate: QtPositioning.coordinate(modelData.lat, modelData.lon)
                    anchorPoint: Qt.point(width / 2, height / 2)
                    sourceItem: Item {
                        width: Kirigami.Units.gridUnit * 3.5
                        height: width
                        Rectangle {
                            id: mask
                            anchors.fill: parent
                            radius: width / 2
                            visible: false
                            layer.enabled: true
                        }
                        Item {
                            id: face
                            anchors.fill: parent
                            visible: false
                            layer.enabled: true
                            Rectangle { anchors.fill: parent; color: Kirigami.Theme.alternateBackgroundColor }
                            Image {
                                anchors.fill: parent
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                sourceSize: Qt.size(parent.width * 2, parent.height * 2)
                                source: "image://thumb/" + marker.modelData.coverMediaId
                            }
                        }
                        MultiEffect { anchors.fill: parent; source: face; maskEnabled: true; maskSource: mask }
                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2
                            color: "transparent"
                            border.width: 2
                            border.color: "white"
                        }
                        Rectangle {
                            visible: marker.modelData.count > 1
                            anchors { right: parent.right; top: parent.top; margins: -4 }
                            height: Kirigami.Units.gridUnit * 1.2
                            width: Math.max(height, countLabel.implicitWidth + 8)
                            radius: height / 2
                            color: Kirigami.Theme.highlightColor
                            QQC2.Label {
                                id: countLabel
                                anchors.centerIn: parent
                                text: marker.modelData.count
                                color: Kirigami.Theme.highlightedTextColor
                                font.pixelSize: Kirigami.Theme.smallFont.pixelSize
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                const c = marker.modelData;
                                if (c.count === 1 || map.zoomLevel >= map.maximumZoomLevel - 1) {
                                    const pad = 0.0005;
                                    page.areaRequested(c.south - pad, c.west - pad, c.north + pad, c.east + pad);
                                } else {
                                    const pad = 0.002;
                                    map.fitViewportToGeoShape(QtPositioning.rectangle(QtPositioning.coordinate(c.north + pad, c.west - pad),
                                                                                       QtPositioning.coordinate(c.south - pad, c.east + pad)), Kirigami.Units.gridUnit * 4);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !page.mapAvailable
        text: i18n("The map is not available")
        explanation: i18n("The OpenStreetMap plugin of Qt Location is not installed (package qt6-location-plugins).")
        icon.name: "dialog-warning"
    }
    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: page.mapAvailable && MapController.pictureCount() === 0
        text: i18n("No pictures with a position yet")
        explanation: i18n("Pictures with GPS data appear here. You can also select pictures in the gallery and set their location.")
    }
}
