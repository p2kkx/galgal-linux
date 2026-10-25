#include "KidsMode.h"
#include "MapController.h"

#include <QtConcurrent>
#include <cmath>

#include "Database.h"
#include "MapClustering.h"
#include "MediaRepository.h"

MapController::MapController(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<WriteCounts>::finished, this, [this] {
        const WriteCounts c = m_watcher.result();
        Q_EMIT locationWritten(c.written, c.databaseOnly, c.failed);
    });
}

MapController::~MapController()
{
    m_watcher.waitForFinished();
}

QVariantList MapController::clustersFor(double south, double west, double north, double east, double zoom) const
{
    QList<GeoPoint> points;
    for (const auto &r : MediaRepository().geoRows(GeoBounds{south, west, north, east})) {
        points.append({r.lat, r.lon, r.id, r.smartMs});
    }
    QVariantList out;
    for (const MapCluster &c : clusterPoints(points, zoom)) {
        out.append(QVariantMap{{QStringLiteral("lat"), c.lat}, {QStringLiteral("lon"), c.lon}, {QStringLiteral("count"), c.count},
                               {QStringLiteral("coverMediaId"), c.coverMediaId}, {QStringLiteral("south"), c.south}, {QStringLiteral("west"), c.west},
                               {QStringLiteral("north"), c.north}, {QStringLiteral("east"), c.east}});
    }
    return out;
}

int MapController::pictureCount() const
{
    return int(MediaRepository().geoRows(std::nullopt).size());
}

void MapController::setLocation(const QList<qint64> &mediaIds, double lat, double lon)
{
    if (KidsMode::active()) {
        return;
    }
    if (!std::isfinite(lat) || !std::isfinite(lon) || std::fabs(lat) > 90 || std::fabs(lon) > 180) {
        return;
    }
    MediaRepository repo;
    QStringList files;
    int dbOnly = 0;
    for (const qint64 id : mediaIds) {
        const auto row = repo.get(id);
        if (!row || row->source == 1) {
            continue;
        }
        repo.updateGps(id, lat, lon);
        if (XmpTags::supportsWriting(row->path)) {
            files << row->path;
        } else {
            ++dbOnly;
        }
    }
    Q_EMIT locationChanged();
    if (m_watcher.isRunning()) {
        m_watcher.waitForFinished();
    }
    m_watcher.setFuture(QtConcurrent::run([files, dbOnly, lat, lon] {
        WriteCounts c;
        c.databaseOnly = dbOnly;
        for (const QString &f : files) {
            switch (GpsWriter::set(f, lat, lon)) {
            case XmpWriteResult::Ok:
                ++c.written;
                break;
            case XmpWriteResult::Unsupported:
                ++c.databaseOnly;
                break;
            default:
                ++c.failed;
            }
        }
        return c;
    }));
}
