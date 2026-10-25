#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QVariantMap>
#include <optional>

#include "MediaTypes.h"

struct MediaRecord {
    qint64 id = 0;
    QString path, folder, name;
    qint64 size = 0, mtimeMs = 0, ctimeMs = 0, birthMs = 0;
    std::optional<qint64> exifTakenMs;
    qint64 smartMs = 0;
    int width = 0, height = 0, orientation = 1;
    MediaType type = MediaType::Photo;
    qint64 durationMs = 0;
    bool favorite = false;
    std::optional<double> lat, lon;
    int source = 0; // 0 local, 1 only in the cloud, 2 local and cloud
    QString remotePath, remoteEtag;
    int missingListings = 0;
};

// Changes whenever the file content may have changed, even if the modification time was restored (editor "replace").
inline qint64 mediaStamp(const MediaRecord &r)
{
    return r.mtimeMs * 31 + r.size;
}

struct GeoBounds {
    double south = -90, west = -180, north = 90, east = 180; // west > east: the box crosses the antimeridian
};

// What the analysis results belong to: the picture itself. Metadata writes (XMP, GPS) change the file size but not this;
// a crop or rotation changes the dimensions or the orientation.
inline qint64 analysisStamp(const MediaRecord &r)
{
    return r.mtimeMs * 31 + qint64(r.width) * 7919 + qint64(r.height) * 104729 + r.orientation;
}

struct MediaFilter {
    bool favoritesOnly = false;
    QString tag;               // manual, or automatic with confidence >= minConfidence
    double minConfidence = 0;
    QString folder;            // including subfolders
    QStringList excludedFolders;
    std::optional<MediaType> type; // photos or videos only
    std::optional<QString> fts; // FTS5 MATCH expression of SearchIndex; set but empty = nothing matches
    std::optional<qint64> smartFrom, smartTo; // smart_ms range, both inclusive
    std::optional<GeoBounds> bounds; // only pictures with a position inside
    qint64 onlyId = 0; // exactly this picture, even a temporary one (see OpenFile)
    qint64 personId = 0; // pictures with a face of this person
    qint64 albumId = 0; // members of this album that are available on this device
};

class MediaRepository
{
public:
    qint64 upsert(const MediaRecord &record);
    void removeByPaths(const QStringList &paths);
    QStringList allFolders() const;
    int removeFolderTree(const QString &folder); // rows in `folder` and below, returns how many
    QHash<QString, MediaRecord> byFolderPrefix(const QString &prefix) const;
    // "WHERE …" (or empty) for `filter` on table `media`, with its named bind values added to `binds`.
    static QString whereClause(const MediaFilter &filter, QVariantMap *binds);
    QList<MediaRecord> list(SortMode mode, const MediaFilter &filter) const;
    QList<MediaRecord> list(SortMode mode, bool favoritesOnly) const;
    std::optional<MediaRecord> get(qint64 id) const;
    void setFavorite(qint64 id, bool favorite);
    void updateOrientation(qint64 id, int orientation);
    struct GeoRow {
        qint64 id = 0, smartMs = 0;
        double lat = 0, lon = 0;
    };
    // Positions only (light query for the map); `bounds` none = everywhere.
    QList<GeoRow> geoRows(const std::optional<GeoBounds> &bounds) const;
    void markExternal(qint64 id);
    bool isExternal(qint64 id) const;
    std::optional<MediaRecord> byPath(const QString &path) const;
    int removeExternal(); // temporary rows of pictures opened from outside the library; returns how many
    void updateGps(qint64 id, std::optional<double> lat, std::optional<double> lon); // none clears the position
    // Cloud bookkeeping is only changed here, never by upsert (a local scan must not reset it).
    void updateCloud(qint64 id, int source, const QString &remotePath, const QString &remoteEtag, int missingListings);
};
