#include "AlbumRepository.h"

#include <QDateTime>
#include <QHostInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include "Database.h"
#include "MediaRepository.h"

namespace {

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QSqlQuery prepared(const QString &sql, const QVariantList &binds = {})
{
    QSqlQuery q(Database::connection());
    q.prepare(sql);
    for (const QVariant &b : binds) {
        q.addBindValue(b);
    }
    return q;
}

void run(const QString &sql, const QVariantList &binds = {})
{
    QSqlQuery q = prepared(sql, binds);
    q.exec();
}

void touch(qint64 albumId)
{
    run(QStringLiteral("UPDATE albums SET modified_ms = ?, dirty = 1 WHERE id = ?"), {nowMs(), albumId});
}

Album fromQuery(const QSqlQuery &q)
{
    Album a;
    a.id = q.value(0).toLongLong();
    a.uuid = q.value(1).toString();
    a.name = q.value(2).toString();
    a.createdMs = q.value(3).toLongLong();
    a.modifiedMs = q.value(4).toLongLong();
    a.etag = q.value(5).toString();
    a.remoteFile = q.value(6).toString();
    a.deleted = !q.value(7).isNull();
    a.deletedMs = q.value(7).toLongLong();
    a.dirty = q.value(8).toBool();
    return a;
}

const QString kAlbumColumns = QStringLiteral("id, uuid, name, created_ms, modified_ms, etag, remote_file, deleted_ms, dirty");

}

QString AlbumRepository::defaultDevice()
{
    return QStringLiteral("galgal-linux@") + QHostInfo::localHostName();
}

qint64 AlbumRepository::create(const QString &nameIn)
{
    const QString name = nameIn.trimmed();
    if (name.isEmpty()) {
        return 0;
    }
    QSqlQuery q = prepared(QStringLiteral("INSERT INTO albums(uuid, name, created_ms, modified_ms, dirty) VALUES (?, ?, ?, ?, 1)"),
                           {QUuid::createUuid().toString(QUuid::WithoutBraces), name, nowMs(), nowMs()});
    return q.exec() ? q.lastInsertId().toLongLong() : 0;
}

void AlbumRepository::rename(qint64 albumId, const QString &name)
{
    if (!name.trimmed().isEmpty()) {
        run(QStringLiteral("UPDATE albums SET name = ? WHERE id = ?"), {name.trimmed(), albumId});
        touch(albumId);
    }
}

void AlbumRepository::addMedia(qint64 albumId, const QList<qint64> &mediaIds)
{
    QSqlDatabase db = Database::connection();
    db.transaction();
    MediaRepository media;
    for (const qint64 id : mediaIds) {
        const auto r = media.get(id);
        if (!r) {
            continue;
        }
        const bool inCloud = r->source != 0 && !r->remotePath.isEmpty();
        const QString key = inCloud ? r->remotePath : QStringLiteral("local:%1:%2|%3").arg(m_device, r->name).arg(r->size);
        run(QStringLiteral("DELETE FROM album_removed WHERE album_id = ? AND key = ?"), {albumId, key});
        run(QStringLiteral("INSERT INTO album_items(album_id, key, media_id, name, size, taken_at, added_ms, local_only_device)"
                           " VALUES (?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(album_id, key) DO UPDATE SET media_id = excluded.media_id"),
            {albumId, key, id, r->name, r->size,
             r->exifTakenMs ? QVariant(QDateTime::fromMSecsSinceEpoch(*r->exifTakenMs).toString(Qt::ISODate)) : QVariant(), nowMs(),
             inCloud ? QVariant() : QVariant(m_device)});
    }
    touch(albumId);
    db.commit();
}

void AlbumRepository::removeMedia(qint64 albumId, const QList<qint64> &mediaIds)
{
    QSqlDatabase db = Database::connection();
    db.transaction();
    for (const qint64 id : mediaIds) {
        QSqlQuery q = prepared(QStringLiteral("SELECT key FROM album_items WHERE album_id = ? AND media_id = ?"), {albumId, id});
        QStringList keys;
        if (q.exec()) {
            while (q.next()) {
                keys << q.value(0).toString();
            }
        }
        for (const QString &key : std::as_const(keys)) {
            run(QStringLiteral("DELETE FROM album_items WHERE album_id = ? AND key = ?"), {albumId, key});
            run(QStringLiteral("INSERT INTO album_removed(album_id, key, removed_ms) VALUES (?, ?, ?)"
                               " ON CONFLICT(album_id, key) DO UPDATE SET removed_ms = excluded.removed_ms"),
                {albumId, key, nowMs()});
        }
    }
    touch(albumId);
    db.commit();
}

QList<qint64> AlbumRepository::deleteAlbum(qint64 albumId)
{
    const QList<qint64> members = mediaIds(albumId);
    QSqlDatabase db = Database::connection();
    db.transaction();
    run(QStringLiteral("DELETE FROM album_items WHERE album_id = ?"), {albumId});
    run(QStringLiteral("DELETE FROM album_removed WHERE album_id = ?"), {albumId});
    run(QStringLiteral("UPDATE albums SET deleted_ms = ?, modified_ms = ?, dirty = 1 WHERE id = ?"), {nowMs(), nowMs(), albumId});
    db.commit();
    return members;
}

QList<Album> AlbumRepository::albums() const
{
    QList<Album> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM albums WHERE deleted_ms IS NULL ORDER BY name COLLATE NOCASE, id").arg(kAlbumColumns));
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    }
    for (Album &a : out) {
        QSqlQuery c = prepared(QStringLiteral("SELECT COUNT(*), (SELECT i.media_id FROM album_items i JOIN media m ON m.id = i.media_id"
                                              " WHERE i.album_id = :id ORDER BY m.smart_ms DESC LIMIT 1) FROM album_items WHERE album_id = :id"));
        c.bindValue(QStringLiteral(":id"), a.id);
        if (c.exec() && c.next()) {
            a.itemCount = c.value(0).toInt();
            a.coverMediaId = c.value(1).toLongLong();
        }
    }
    return out;
}

std::optional<Album> AlbumRepository::get(qint64 albumId) const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM albums WHERE id = ?").arg(kAlbumColumns), {albumId});
    if (q.exec() && q.next()) {
        return fromQuery(q);
    }
    return std::nullopt;
}

std::optional<Album> AlbumRepository::findByUuid(const QString &uuid) const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM albums WHERE uuid = ?").arg(kAlbumColumns), {uuid});
    if (q.exec() && q.next()) {
        return fromQuery(q);
    }
    return std::nullopt;
}

QList<qint64> AlbumRepository::albumsOf(qint64 mediaId) const
{
    QList<qint64> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT DISTINCT i.album_id FROM album_items i JOIN albums a ON a.id = i.album_id"
                                          " WHERE i.media_id = ? AND a.deleted_ms IS NULL ORDER BY i.album_id"),
                           {mediaId});
    if (q.exec()) {
        while (q.next()) {
            out << q.value(0).toLongLong();
        }
    }
    return out;
}

QList<qint64> AlbumRepository::mediaIds(qint64 albumId) const
{
    QList<qint64> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT media_id FROM album_items WHERE album_id = ? AND media_id IS NOT NULL ORDER BY added_ms, key"), {albumId});
    if (q.exec()) {
        while (q.next()) {
            out << q.value(0).toLongLong();
        }
    }
    return out;
}

QList<AlbumItemInfo> AlbumRepository::items(qint64 albumId) const
{
    QList<AlbumItemInfo> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT key, media_id, name, rel_path, taken_at, local_only_device, size, added_ms FROM album_items"
                                          " WHERE album_id = ? ORDER BY added_ms, key"),
                           {albumId});
    if (q.exec()) {
        while (q.next()) {
            AlbumItemInfo i;
            i.key = q.value(0).toString();
            i.mediaId = q.value(1).toLongLong();
            i.name = q.value(2).toString();
            i.relPath = q.value(3).toString();
            i.takenAt = q.value(4).toString();
            i.localOnlyDevice = q.value(5).toString();
            i.size = q.value(6).toLongLong();
            i.addedMs = q.value(7).toLongLong();
            out.append(i);
        }
    }
    return out;
}

void AlbumRepository::setItemMedia(qint64 albumId, const QString &key, qint64 mediaId)
{
    run(QStringLiteral("UPDATE album_items SET media_id = ? WHERE album_id = ? AND key = ?"), {mediaId > 0 ? QVariant(mediaId) : QVariant(), albumId, key});
}

qint64 AlbumRepository::lastUsedAlbum() const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT value FROM app_state WHERE key = 'last_album'"));
    if (q.exec() && q.next()) {
        const qint64 id = q.value(0).toLongLong();
        const auto album = get(id);
        return album && !album->deleted ? id : 0;
    }
    return 0;
}

void AlbumRepository::setLastUsedAlbum(qint64 albumId)
{
    run(QStringLiteral("INSERT INTO app_state(key, value) VALUES ('last_album', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value"), {QString::number(albumId)});
}

QList<qint64> AlbumRepository::dirtyAlbums() const
{
    QList<qint64> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT id FROM albums WHERE dirty = 1 ORDER BY id"));
    if (q.exec()) {
        while (q.next()) {
            out << q.value(0).toLongLong();
        }
    }
    return out;
}

void AlbumRepository::markClean(qint64 albumId, const QString &etag, const QString &remoteFile)
{
    run(QStringLiteral("UPDATE albums SET dirty = 0, etag = ?, remote_file = ? WHERE id = ?"),
        {etag.isEmpty() ? QVariant() : QVariant(etag), remoteFile.isEmpty() ? QVariant() : QVariant(remoteFile), albumId});
}

void AlbumRepository::setDirty(qint64 albumId, bool dirty)
{
    run(QStringLiteral("UPDATE albums SET dirty = ? WHERE id = ?"), {dirty ? 1 : 0, albumId});
}

void AlbumRepository::setRemote(qint64 albumId, const QString &etag, const QString &remoteFile)
{
    run(QStringLiteral("UPDATE albums SET etag = ?, remote_file = ? WHERE id = ?"),
        {etag.isEmpty() ? QVariant() : QVariant(etag), remoteFile.isEmpty() ? QVariant() : QVariant(remoteFile), albumId});
}

QList<Album> AlbumRepository::allIncludingDeleted() const
{
    QList<Album> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM albums ORDER BY id").arg(kAlbumColumns));
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    }
    return out;
}

QList<AlbumRemovedInfo> AlbumRepository::removedOf(qint64 albumId) const
{
    QList<AlbumRemovedInfo> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT key, removed_ms FROM album_removed WHERE album_id = ? ORDER BY key"), {albumId});
    if (q.exec()) {
        while (q.next()) {
            out.append({q.value(0).toString(), q.value(1).toLongLong()});
        }
    }
    return out;
}

qint64 AlbumRepository::createRemote(const QString &uuid, const QString &name, qint64 createdMs, qint64 modifiedMs)
{
    QSqlQuery q = prepared(QStringLiteral("INSERT INTO albums(uuid, name, created_ms, modified_ms, dirty) VALUES (?, ?, ?, ?, 0)"), {uuid, name, createdMs, modifiedMs});
    return q.exec() ? q.lastInsertId().toLongLong() : 0;
}

void AlbumRepository::replaceContents(qint64 albumId, const QString &name, qint64 modifiedMs, const QList<AlbumItemInfo> &items, const QList<AlbumRemovedInfo> &removed)
{
    QSqlDatabase db = Database::connection();
    db.transaction();
    run(QStringLiteral("UPDATE albums SET name = ?, modified_ms = ?, deleted_ms = NULL WHERE id = ?"), {name, modifiedMs, albumId});
    run(QStringLiteral("DELETE FROM album_items WHERE album_id = ?"), {albumId});
    run(QStringLiteral("DELETE FROM album_removed WHERE album_id = ?"), {albumId});
    for (const AlbumItemInfo &i : items) {
        run(QStringLiteral("INSERT OR REPLACE INTO album_items(album_id, key, media_id, rel_path, name, size, taken_at, added_ms, local_only_device)"
                           " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"),
            {albumId, i.key, i.mediaId > 0 ? QVariant(i.mediaId) : QVariant(), i.relPath.isEmpty() ? QVariant() : QVariant(i.relPath), i.name, i.size,
             i.takenAt.isEmpty() ? QVariant() : QVariant(i.takenAt), i.addedMs, i.localOnlyDevice.isEmpty() ? QVariant() : QVariant(i.localOnlyDevice)});
    }
    for (const AlbumRemovedInfo &r : removed) {
        run(QStringLiteral("INSERT OR REPLACE INTO album_removed(album_id, key, removed_ms) VALUES (?, ?, ?)"), {albumId, r.key, r.removedMs});
    }
    db.commit();
}

void AlbumRepository::setDeleted(qint64 albumId, qint64 deletedMs)
{
    QSqlDatabase db = Database::connection();
    db.transaction();
    run(QStringLiteral("DELETE FROM album_items WHERE album_id = ?"), {albumId});
    run(QStringLiteral("DELETE FROM album_removed WHERE album_id = ?"), {albumId});
    run(QStringLiteral("UPDATE albums SET deleted_ms = ?, modified_ms = ? WHERE id = ?"), {deletedMs, deletedMs, albumId});
    db.commit();
}

void AlbumRepository::purge(qint64 albumId)
{
    run(QStringLiteral("DELETE FROM albums WHERE id = ?"), {albumId});
}
