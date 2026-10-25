#include "CloudLinker.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

#include "Database.h"

namespace {

void exec(const QString &sql, const QVariantList &binds)
{
    QSqlQuery q(Database::connection());
    q.prepare(sql);
    for (const QVariant &b : binds) {
        q.addBindValue(b);
    }
    q.exec();
}

// Moves what the user attached to `dropId` over to `keepId`, then deletes `dropId`.
void mergeInto(qint64 keepId, qint64 dropId)
{
    exec(QStringLiteral("UPDATE media SET favorite = 1 WHERE id = ? AND (SELECT favorite FROM media WHERE id = ?) = 1"), {keepId, dropId});
    exec(QStringLiteral("UPDATE OR IGNORE media_tags SET media_id = ? WHERE media_id = ?"), {keepId, dropId});
    exec(QStringLiteral("UPDATE OR IGNORE media_people SET media_id = ? WHERE media_id = ?"), {keepId, dropId});
    exec(QStringLiteral("UPDATE OR IGNORE album_items SET media_id = ? WHERE media_id = ?"), {keepId, dropId}); // albums follow the picture
    exec(QStringLiteral("DELETE FROM media WHERE id = ?"), {dropId});
}

}

void CloudLinker::link(qint64 mediaId, const QString &localPath) const
{
    const QString remote = remoteFor(localPath);
    if (remote.isEmpty()) {
        return;
    }
    linkTo(mediaId, remote);
}

void CloudLinker::linkTo(qint64 mediaId, const QString &remote)
{
    QString etag;
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT id, remote_etag FROM media WHERE source = 1 AND remote_path = ? AND id != ?"));
    q.addBindValue(remote);
    q.addBindValue(mediaId);
    if (q.exec() && q.next()) {
        const qint64 cloudId = q.value(0).toLongLong();
        etag = q.value(1).toString();
        mergeInto(mediaId, cloudId);
    }
    exec(QStringLiteral("UPDATE media SET source = 2, remote_path = ?, remote_etag = COALESCE(NULLIF(?, ''), remote_etag) WHERE id = ?"), {remote, etag, mediaId});
}

QList<MediaRecord> CloudLinker::unlink(const QList<MediaRecord> &goneRows) const
{
    QList<MediaRecord> toDelete;
    for (const MediaRecord &r : goneRows) {
        if (r.source != 2 || r.remotePath.isEmpty()) {
            toDelete.append(r);
            continue;
        }
        const QString path = QStringLiteral("nextcloud:") + r.remotePath;
        const int slash = r.remotePath.lastIndexOf(QLatin1Char('/'));
        QSqlQuery existing(Database::connection());
        existing.prepare(QStringLiteral("SELECT id FROM media WHERE path = ?"));
        existing.addBindValue(path);
        if (existing.exec() && existing.next()) {
            mergeInto(existing.value(0).toLongLong(), r.id); // a cloud row for it is there already
            continue;
        }
        exec(QStringLiteral("UPDATE media SET path = ?, folder = ?, source = 1 WHERE id = ?"),
             {path, QString(QStringLiteral("nextcloud:") + r.remotePath.left(slash)), r.id});
    }
    return toDelete;
}
