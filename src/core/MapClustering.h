#pragma once

#include <QList>
#include <QtGlobal>

struct GeoPoint {
    double lat = 0, lon = 0;
    qint64 mediaId = 0;
    qint64 whenMs = 0; // the newest picture of a cluster is its cover
};

struct MapCluster {
    double lat = 0, lon = 0; // centroid (a lone point keeps its exact position)
    int count = 0;
    qint64 coverMediaId = 0;
    QList<qint64> mediaIds;
    double south = 0, west = 0, north = 0, east = 0; // bounding box of the members
};

// Groups points that are closer than `cellPixels` on a Web-Mercator map at `zoom` (256 px world at zoom 0).
// Invalid points (NaN, |lat| > 90, |lon| > 180, exactly 0/0 = "no GPS") are dropped; latitudes beyond ±85.0511° are
// clamped for the projection. Identical coordinates are always one cluster. Works across the antimeridian.
QList<MapCluster> clusterPoints(const QList<GeoPoint> &points, double zoom, double cellPixels = 80);
