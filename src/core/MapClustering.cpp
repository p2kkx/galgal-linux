#include "MapClustering.h"

#include <QHash>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kMaxLat = 85.0511287798;
constexpr double kPi = 3.14159265358979323846;

struct Item {
    const GeoPoint *p;
    double x, y;
};

struct Work {
    double cx, cy;      // centroid in pixels
    int count = 0;
    QList<const GeoPoint *> members;
    double minLat = 90, maxLat = -90;
    QList<double> lons;
};

bool valid(const GeoPoint &p)
{
    return std::isfinite(p.lat) && std::isfinite(p.lon) && std::fabs(p.lat) <= 90 && std::fabs(p.lon) <= 180 && !(p.lat == 0 && p.lon == 0);
}

double wrapDelta(double d, double world)
{
    if (d > world / 2) {
        return d - world;
    }
    if (d < -world / 2) {
        return d + world;
    }
    return d;
}

}

QList<MapCluster> clusterPoints(const QList<GeoPoint> &points, double zoom, double cellPixels)
{
    const double world = 256.0 * std::pow(2.0, zoom);
    const int cols = std::max(1, int(std::ceil(world / cellPixels)));
    auto key = [&](int cx, int cy) { return qint64(cy) * (cols + 2) + ((cx % cols) + cols) % cols; };

    QList<Work> clusters;
    QHash<qint64, QList<int>> grid; // cell of the cluster's first point → cluster indices
    for (const GeoPoint &p : points) {
        if (!valid(p)) {
            continue;
        }
        const double lat = std::clamp(p.lat, -kMaxLat, kMaxLat);
        const double rad = lat * kPi / 180.0;
        const double x = (p.lon + 180.0) / 360.0 * world;
        const double y = (1.0 - std::log(std::tan(rad) + 1.0 / std::cos(rad)) / kPi) / 2.0 * world;
        const int cx = int(std::floor(x / cellPixels)), cy = int(std::floor(y / cellPixels));
        int found = -1;
        double best = cellPixels * cellPixels;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const auto it = grid.constFind(key(cx + dx, cy + dy));
                if (it == grid.constEnd()) {
                    continue;
                }
                for (const int idx : *it) {
                    const double ddx = wrapDelta(x - clusters[idx].cx, world), ddy = y - clusters[idx].cy;
                    const double d2 = ddx * ddx + ddy * ddy;
                    if (d2 <= best) {
                        best = d2;
                        found = idx;
                    }
                }
            }
        }
        if (found < 0) {
            Work w;
            w.cx = x;
            w.cy = y;
            clusters.append(w);
            found = int(clusters.size()) - 1;
            grid[key(cx, cy)].append(found);
        }
        Work &w = clusters[found];
        ++w.count;
        if (w.count > 1) {
            w.cx += wrapDelta(x - w.cx, world) / w.count;
            w.cx = std::fmod(w.cx + world, world);
            w.cy += (y - w.cy) / w.count;
        }
        w.members.append(&p);
        w.minLat = std::min(w.minLat, p.lat);
        w.maxLat = std::max(w.maxLat, p.lat);
        w.lons.append(p.lon);
    }

    QList<MapCluster> out;
    out.reserve(clusters.size());
    for (const Work &w : std::as_const(clusters)) {
        MapCluster c;
        c.count = w.count;
        const GeoPoint *newest = w.members.first();
        for (const GeoPoint *m : w.members) {
            c.mediaIds << m->mediaId;
            if (m->whenMs > newest->whenMs || (m->whenMs == newest->whenMs && m->mediaId > newest->mediaId)) {
                newest = m;
            }
        }
        c.coverMediaId = newest->mediaId;
        if (w.count == 1) {
            c.lat = w.members.first()->lat;
            c.lon = w.members.first()->lon;
        } else {
            c.lon = w.cx / world * 360.0 - 180.0;
            c.lat = std::atan(std::sinh(kPi * (1.0 - 2.0 * w.cy / world))) * 180.0 / kPi;
        }
        // longitude extent: the smallest arc that holds all members (it may cross the antimeridian)
        double minLon = w.lons.first(), maxLon = minLon;
        const double ref = minLon;
        double lo = 0, hi = 0;
        for (const double lon : w.lons) {
            double d = lon - ref;
            if (d > 180) {
                d -= 360;
            } else if (d < -180) {
                d += 360;
            }
            lo = std::min(lo, d);
            hi = std::max(hi, d);
        }
        minLon = ref + lo;
        maxLon = ref + hi;
        auto norm = [](double v) { return v > 180 ? v - 360 : (v < -180 ? v + 360 : v); };
        c.south = w.minLat;
        c.north = w.maxLat;
        c.west = norm(minLon);
        c.east = norm(maxLon);
        out.append(c);
    }
    return out;
}
