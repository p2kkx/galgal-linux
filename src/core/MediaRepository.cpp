#include "MediaRepository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include "Database.h"

namespace {

const QString columns = QStringLiteral(
    "id, path, folder, name, size, mtime_ms, ctime_ms, birth_ms, exif_taken_ms, smart_ms, width, height, orientation,"
    " media_type, duration_ms, favorite, latitude, longitude, source, remote_path, remote_etag, missing_listings");

QVariant opt(const std::optional<qint64> &v)
{
    return v ? QVariant::fromValue(*v) : QVariant();
}

QVariant opt(const std::optional<double> &v)
{
    return v ? QVariant(*v) : QVariant();
}

MediaRecord fromQuery(const QSqlQuery &q)
{
    MediaRecord r;
    r.id = q.value(0).toLongLong();
    r.path = q.value(1).toString();
    r.folder = q.value(2).toString();
    r.name = q.value(3).toString();
    r.size = q.value(4).toLongLong();
    r.mtimeMs = q.value(5).toLongLong();
    r.ctimeMs = q.value(6).toLongLong();
    r.birthMs = q.value(7).toLongLong();
    if (!q.value(8).isNull()) {
        r.exifTakenMs = q.value(8).toLongLong();
    }
    r.smartMs = q.value(9).toLongLong();
    r.width = q.value(10).toInt();
    r.height = q.value(11).toInt();
    r.orientation = q.value(12).toInt();
    r.type = static_cast<MediaType>(q.value(13).toInt());
    r.durationMs = q.value(14).toLongLong();
    r.favorite = q.value(15).toBool();
    if (!q.value(16).isNull()) {
        r.lat = q.value(16).toDouble();
    }
    if (!q.value(17).isNull()) {
        r.lon = q.value(17).toDouble();
    }
    r.source = q.value(18).toInt();
    r.remotePath = q.value(19).toString();
    r.remoteEtag = q.value(20).toString();
    r.missingListings = q.value(21).toInt();
    return r;
}

QString boundsClause(const GeoBounds &b, QVariantMap *binds)
{
    binds->insert(QStringLiteral(":south"), b.south);
    binds->insert(QStringLiteral(":north"), b.north);
    binds->insert(QStringLiteral(":west"), b.west);
    binds->insert(QStringLiteral(":east"), b.east);
    const QString lon = b.west <= b.east ? QStringLiteral("(media.longitude >= :west AND media.longitude <= :east)")
                                         : QStringLiteral("(media.longitude >= :west OR media.longitude <= :east)");
    return QStringLiteral("(media.latitude IS NOT NULL AND media.longitude IS NOT NULL AND media.latitude >= :south AND media.latitude <= :north AND %1)").arg(lon);
}

QString orderBy(SortMode mode)
{
    switch (mode) {
    case SortMode::Smart:
        return QStringLiteral("smart_ms DESC, id");
    case SortMode::ExifTaken:
        return QStringLiteral("COALESCE(exif_taken_ms, smart_ms) DESC, id");
    case SortMode::FileCreated:
        return QStringLiteral("birth_ms DESC, id");
    case SortMode::FileModified:
        return QStringLiteral("mtime_ms DESC, id");
    case SortMode::Name:
        return QStringLiteral("name COLLATE NOCASE ASC, id");
    }
    return QStringLiteral("id");
}

}

qint64 MediaRepository::upsert(const MediaRecord &r)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral(
        "INSERT INTO media (path, folder, name, size, mtime_ms, ctime_ms, birth_ms, exif_taken_ms, smart_ms, width, height,"
        " orientation, media_type, duration_ms, favorite, latitude, longitude, source, remote_path, remote_etag, missing_listings)"
        " VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"
        " ON CONFLICT(path) DO UPDATE SET folder=excluded.folder, name=excluded.name, size=excluded.size,"
        " mtime_ms=excluded.mtime_ms, ctime_ms=excluded.ctime_ms, birth_ms=excluded.birth_ms,"
        " exif_taken_ms=excluded.exif_taken_ms, smart_ms=excluded.smart_ms, width=excluded.width,"
        " height=excluded.height, orientation=excluded.orientation, media_type=excluded.media_type,"
        " duration_ms=excluded.duration_ms, latitude=excluded.latitude, longitude=excluded.longitude, external=0"
        " RETURNING id"));
    q.addBindValue(r.path);
    q.addBindValue(r.folder);
    q.addBindValue(r.name);
    q.addBindValue(r.size);
    q.addBindValue(r.mtimeMs);
    q.addBindValue(r.ctimeMs);
    q.addBindValue(r.birthMs);
    q.addBindValue(opt(r.exifTakenMs));
    q.addBindValue(r.smartMs);
    q.addBindValue(r.width);
    q.addBindValue(r.height);
    q.addBindValue(r.orientation);
    q.addBindValue(static_cast<int>(r.type));
    q.addBindValue(r.durationMs);
    q.addBindValue(r.favorite ? 1 : 0);
    q.addBindValue(opt(r.lat));
    q.addBindValue(opt(r.lon));
    q.addBindValue(r.source);
    q.addBindValue(r.remotePath.isEmpty() ? QVariant() : QVariant(r.remotePath));
    q.addBindValue(r.remoteEtag.isEmpty() ? QVariant() : QVariant(r.remoteEtag));
    q.addBindValue(r.missingListings);
    if (q.exec() && q.next()) {
        const qint64 id = q.value(0).toLongLong();
        // the name or content may have changed (or the id was freed and reused): SearchIndex::syncMissing indexes it again
        QSqlQuery drop(Database::connection());
        drop.prepare(QStringLiteral("DELETE FROM search_fts WHERE rowid = ?"));
        drop.addBindValue(id);
        drop.exec();
        return id;
    }
    qWarning("upsert failed: %s", qPrintable(q.lastError().text()));
    return 0;
}

void MediaRepository::removeByPaths(const QStringList &paths)
{
    QSqlQuery drop(Database::connection());
    drop.prepare(QStringLiteral("DELETE FROM search_fts WHERE rowid IN (SELECT id FROM media WHERE path = ?)"));
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("DELETE FROM media WHERE path = ?"));
    for (const auto &p : paths) {
        drop.addBindValue(p);
        drop.exec();
        q.addBindValue(p);
        q.exec();
    }
}

QHash<QString, MediaRecord> MediaRepository::byFolderPrefix(const QString &prefix) const
{
    QHash<QString, MediaRecord> out;
    QSqlQuery q(Database::connection());
    // folder = prefix or a subfolder of it
    q.prepare(QStringLiteral("SELECT %1 FROM media WHERE external = 0 AND (folder = :p OR substr(folder, 1, length(:p) + 1) = :p || '/')").arg(columns));
    q.bindValue(QStringLiteral(":p"), prefix);
    if (q.exec()) {
        while (q.next()) {
            const MediaRecord r = fromQuery(q);
            out.insert(r.path, r);
        }
    }
    return out;
}

QString MediaRepository::whereClause(const MediaFilter &filter, QVariantMap *binds)
{
    QStringList where;
    if (filter.favoritesOnly) {
        where << QStringLiteral("favorite = 1");
    }
    if (!filter.tag.isEmpty()) {
        where << QStringLiteral("EXISTS (SELECT 1 FROM media_tags mt JOIN tags t ON t.id = mt.tag_id"
                                " WHERE mt.media_id = media.id AND t.name = :tag AND (mt.source = 0 OR mt.confidence >= :minConfidence))");
        binds->insert(QStringLiteral(":tag"), filter.tag);
        binds->insert(QStringLiteral(":minConfidence"), filter.minConfidence);
    }
    if (!filter.folder.isEmpty()) {
        where << QStringLiteral("(folder = :folder OR substr(folder, 1, length(:folder) + 1) = :folder || '/')");
        binds->insert(QStringLiteral(":folder"), filter.folder);
    }
    if (filter.type) {
        where << QStringLiteral("media_type = :mediaType");
        binds->insert(QStringLiteral(":mediaType"), static_cast<int>(*filter.type));
    }
    if (filter.albumId > 0) {
        where << QStringLiteral("media.id IN (SELECT media_id FROM album_items WHERE album_id = :album AND media_id IS NOT NULL)");
        binds->insert(QStringLiteral(":album"), filter.albumId);
    }
    if (filter.fts) {
        if (filter.fts->isEmpty()) {
            where << QStringLiteral("0");
        } else {
            where << QStringLiteral("media.id IN (SELECT media_id FROM search_fts WHERE search_fts MATCH :fts)");
            binds->insert(QStringLiteral(":fts"), *filter.fts);
        }
    }
    if (filter.smartFrom) {
        where << QStringLiteral("media.smart_ms >= :smartFrom");
        binds->insert(QStringLiteral(":smartFrom"), *filter.smartFrom);
    }
    if (filter.smartTo) {
        where << QStringLiteral("media.smart_ms <= :smartTo");
        binds->insert(QStringLiteral(":smartTo"), *filter.smartTo);
    }
    if (filter.onlyId > 0) {
        where << QStringLiteral("media.id = :onlyId");
        binds->insert(QStringLiteral(":onlyId"), filter.onlyId);
    } else {
        where << QStringLiteral("media.external = 0");
    }
    if (filter.bounds) {
        where << boundsClause(*filter.bounds, binds);
    }
    if (filter.personId > 0) {
        where << QStringLiteral("media.id IN (SELECT media_id FROM faces WHERE person_id = :person)");
        binds->insert(QStringLiteral(":person"), filter.personId);
    }
    for (int i = 0; i < filter.excludedFolders.size(); ++i) {
        const QString name = QStringLiteral(":ex%1").arg(i);
        where << QStringLiteral("NOT (folder = %1 OR substr(folder, 1, length(%1) + 1) = %1 || '/')").arg(name);
        binds->insert(name, filter.excludedFolders[i]);
    }
    return where.isEmpty() ? QString() : QStringLiteral("WHERE ") + where.join(QStringLiteral(" AND "));
}

QList<MediaRecord> MediaRepository::list(SortMode mode, const MediaFilter &filter) const
{
    QVariantMap binds;
    const QString where = whereClause(filter, &binds);
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT %1 FROM media %2 ORDER BY %3").arg(columns, where, orderBy(mode)));
    for (auto it = binds.cbegin(); it != binds.cend(); ++it) {
        q.bindValue(it.key(), it.value());
    }
    QList<MediaRecord> out;
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    } else {
        qWarning("list failed: %s", qPrintable(q.lastError().text()));
    }
    return out;
}

QList<MediaRecord> MediaRepository::list(SortMode mode, bool favoritesOnly) const
{
    MediaFilter filter;
    filter.favoritesOnly = favoritesOnly;
    return list(mode, filter);
}

std::optional<MediaRecord> MediaRepository::get(qint64 id) const
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT %1 FROM media WHERE id = ?").arg(columns));
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        return fromQuery(q);
    }
    return std::nullopt;
}

void MediaRepository::setFavorite(qint64 id, bool favorite)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE media SET favorite = ? WHERE id = ?"));
    q.addBindValue(favorite ? 1 : 0);
    q.addBindValue(id);
    q.exec();
}

void MediaRepository::updateCloud(qint64 id, int source, const QString &remotePath, const QString &remoteEtag, int missingListings)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE media SET source = ?, remote_path = ?, remote_etag = ?, missing_listings = ? WHERE id = ?"));
    q.addBindValue(source);
    q.addBindValue(remotePath.isEmpty() ? QVariant() : QVariant(remotePath));
    q.addBindValue(remoteEtag.isEmpty() ? QVariant() : QVariant(remoteEtag));
    q.addBindValue(missingListings);
    q.addBindValue(id);
    q.exec();
}

void MediaRepository::updateOrientation(qint64 id, int orientation)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE media SET orientation = ? WHERE id = ?"));
    q.addBindValue(orientation);
    q.addBindValue(id);
    q.exec();
}

QStringList MediaRepository::allFolders() const
{
    QStringList out;
    QSqlQuery q(Database::connection());
    q.exec(QStringLiteral("SELECT DISTINCT folder FROM media WHERE external = 0"));
    while (q.next()) {
        out.append(q.value(0).toString());
    }
    return out;
}

int MediaRepository::removeFolderTree(const QString &folder)
{
    QSqlQuery drop(Database::connection());
    drop.prepare(QStringLiteral("DELETE FROM search_fts WHERE rowid IN (SELECT id FROM media WHERE folder = :p OR substr(folder, 1, length(:p) + 1) = :p || '/')"));
    drop.bindValue(QStringLiteral(":p"), folder);
    drop.exec();
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("DELETE FROM media WHERE folder = :p OR substr(folder, 1, length(:p) + 1) = :p || '/'"));
    q.bindValue(QStringLiteral(":p"), folder);
    return q.exec() ? q.numRowsAffected() : 0;
}

void MediaRepository::updateGps(qint64 id, std::optional<double> lat, std::optional<double> lon)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE media SET latitude = :lat, longitude = :lon WHERE id = :id"));
    q.bindValue(QStringLiteral(":lat"), lat && lon ? QVariant(*lat) : QVariant());
    q.bindValue(QStringLiteral(":lon"), lat && lon ? QVariant(*lon) : QVariant());
    q.bindValue(QStringLiteral(":id"), id);
    q.exec();
}

QList<MediaRepository::GeoRow> MediaRepository::geoRows(const std::optional<GeoBounds> &bounds) const
{
    QVariantMap binds;
    const QString where = (bounds ? boundsClause(*bounds, &binds) : QStringLiteral("(media.latitude IS NOT NULL AND media.longitude IS NOT NULL)")) + QStringLiteral(" AND media.external = 0");
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT id, latitude, longitude, smart_ms FROM media media WHERE %1").arg(where));
    for (auto it = binds.cbegin(); it != binds.cend(); ++it) {
        q.bindValue(it.key(), it.value());
    }
    QList<GeoRow> out;
    if (q.exec()) {
        while (q.next()) {
            out.append({q.value(0).toLongLong(), q.value(3).toLongLong(), q.value(1).toDouble(), q.value(2).toDouble()});
        }
    }
    return out;
}

void MediaRepository::markExternal(qint64 id)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE media SET external = 1 WHERE id = ?"));
    q.addBindValue(id);
    q.exec();
}

int MediaRepository::removeExternal()
{
    QSqlQuery drop(Database::connection());
    drop.exec(QStringLiteral("DELETE FROM search_fts WHERE rowid IN (SELECT id FROM media WHERE external = 1)"));
    QSqlQuery q(Database::connection());
    return q.exec(QStringLiteral("DELETE FROM media WHERE external = 1")) ? q.numRowsAffected() : 0;
}

std::optional<MediaRecord> MediaRepository::byPath(const QString &path) const
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT %1 FROM media WHERE path = ?").arg(columns));
    q.addBindValue(path);
    if (q.exec() && q.next()) {
        return fromQuery(q);
    }
    return std::nullopt;
}

bool MediaRepository::isExternal(qint64 id) const
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT external FROM media WHERE id = ?"));
    q.addBindValue(id);
    return q.exec() && q.next() && q.value(0).toInt() == 1;
}
