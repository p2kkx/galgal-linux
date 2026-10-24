#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QVariantList>

#include "GpsWriter.h"

// QML bridge for the map: clusters of the pictures that have a position, and "set location".
class MapController : public QObject
{
    Q_OBJECT

public:
    struct WriteCounts {
        int written = 0, databaseOnly = 0, failed = 0;
    };

    explicit MapController(QObject *parent = nullptr);
    ~MapController() override;

    // {lat, lon, count, coverMediaId, south, west, north, east} per cluster inside the view (west > east = across the antimeridian)
    Q_INVOKABLE QVariantList clustersFor(double south, double west, double north, double east, double zoom) const;
    Q_INVOKABLE int pictureCount() const; // pictures with a position at all
    // The database changes at once; the files follow in the background (locationWritten). Cloud-only pictures are left alone.
    Q_INVOKABLE void setLocation(const QList<qint64> &mediaIds, double lat, double lon);

Q_SIGNALS:
    void locationChanged();
    // files written, formats without EXIF GPS (database only), files that could not be written
    void locationWritten(int written, int databaseOnly, int failed);

private:
    QFutureWatcher<WriteCounts> m_watcher;
};
