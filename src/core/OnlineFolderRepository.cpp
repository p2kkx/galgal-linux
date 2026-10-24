#include "OnlineFolderRepository.h"

#include <KLocalizedString>
#include <QFileInfo>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>

#include "Database.h"
#include "MediaDates.h"
#include "MediaRepository.h"
#include "MediaTypes.h"

namespace {

QString normalized(QString path)
{
    while (path.size() > 1 && path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    return path.isEmpty() ? QStringLiteral("/") : path;
}

bool isInside(const QString &path, const QString &folder)
{
    return folder == QLatin1String("/") || path == folder || path.startsWith(folder + QLatin1Char('/'));
}

std::optional<MediaType> typeFor(const QString &name)
{
    const QString ext = QFileInfo(name).suffix().toLower();
    if (MediaExtensions::photos.contains(ext)) {
        return MediaType::Photo;
    }
    if (MediaExtensions::videos.contains(ext)) {
        return MediaType::Video;
    }
    return std::nullopt;
}

// Everything below `folder`; false if any listing failed.
bool listTree(WebDavClient &dav, const QString &folder, QList<DavEntry> *files, QString *error, int *status)
{
    QStringList pending{folder};
    while (!pending.isEmpty()) {
        const QString dir = pending.takeFirst();
        DavResult res;
        const QList<DavEntry> entries = dav.list(dir, &res);
        if (res.status != 207) {
            *error = res.error.isEmpty() ? i18n("The server answered with HTTP %1", res.status) : res.error;
            *status = res.status;
            return false;
        }
        for (const DavEntry &e : entries) {
            if (e.isDir) {
                pending.append(e.path);
            } else {
                files->append(e);
            }
        }
    }
    return true;
}

}

QString OnlineFolderRepository::rowPrefix(const QString &remoteFolder)
{
    const QString f = normalized(remoteFolder);
    return f == QLatin1String("/") ? QStringLiteral("nextcloud:") : QStringLiteral("nextcloud:") + f;
}

QStringList OnlineFolderRepository::selected() const
{
    QStringList out;
    QSqlQuery q(Database::connection());
    if (q.exec(QStringLiteral("SELECT path FROM online_folders ORDER BY path"))) {
        while (q.next()) {
            out << q.value(0).toString();
        }
    }
    return out;
}

void OnlineFolderRepository::setMlEnabled(const QString &remoteFolder, bool enabled)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE online_folders SET ml_enabled = ? WHERE path = ?"));
    q.addBindValue(enabled ? 1 : 0);
    q.addBindValue(normalized(remoteFolder));
    q.exec();
}

QStringList OnlineFolderRepository::mlEnabledFolders() const
{
    QStringList out;
    QSqlQuery q(Database::connection());
    if (q.exec(QStringLiteral("SELECT path FROM online_folders WHERE ml_enabled = 1 ORDER BY path"))) {
        while (q.next()) {
            out << q.value(0).toString();
        }
    }
    return out;
}

void OnlineFolderRepository::setSelected(const QStringList &remoteFolders)
{
    QSet<QString> wanted;
    for (const QString &f : remoteFolders) {
        wanted.insert(normalized(f));
    }
    QSqlDatabase db = Database::connection();
    db.transaction();
    for (const QString &existing : selected()) {
        if (!wanted.contains(existing)) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral("DELETE FROM online_folders WHERE path = ?"));
            q.addBindValue(existing);
            q.exec();
        }
    }
    for (const QString &f : std::as_const(wanted)) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("INSERT OR IGNORE INTO online_folders(path) VALUES (?)"));
        q.addBindValue(f);
        q.exec();
    }
    db.commit();
}

OnlineFolderRepository::RefreshResult OnlineFolderRepository::refresh(WebDavClient &dav, const QString &remoteFolderIn, bool force, qint64 nowMs)
{
    const QString folder = normalized(remoteFolderIn);
    RefreshResult result;
    {
        QSqlQuery q(Database::connection());
        q.prepare(QStringLiteral("SELECT last_listed_ms FROM online_folders WHERE path = ?"));
        q.addBindValue(folder);
        if (!force && q.exec() && q.next() && q.value(0).toLongLong() > 0 && nowMs - q.value(0).toLongLong() < kRefreshIntervalMs) {
            result.throttled = true;
            return result;
        }
    }
    QList<DavEntry> files;
    if (!listTree(dav, folder, &files, &result.error, &result.status)) {
        result.failed = true;
        return result;
    }

    MediaRepository media;
    const QHash<QString, MediaRecord> known = media.byFolderPrefix(rowPrefix(folder));
    // pictures the desktop client syncs to this computer are local + cloud rows already (source 2): only their etag follows
    QHash<QString, MediaRecord> synced;
    {
        QSqlQuery q(Database::connection());
        q.prepare(QStringLiteral("SELECT id FROM media WHERE source = 2 AND remote_path IS NOT NULL"
                                 " AND (:f = '/' OR remote_path = :f OR substr(remote_path, 1, length(:f) + 1) = :f || '/')"));
        q.bindValue(QStringLiteral(":f"), folder);
        if (q.exec()) {
            while (q.next()) {
                if (const auto r = media.get(q.value(0).toLongLong())) {
                    synced.insert(r->remotePath, *r);
                }
            }
        }
    }
    QSet<QString> seen;
    QSqlDatabase db = Database::connection();
    db.transaction();
    for (const DavEntry &e : std::as_const(files)) {
        const auto type = typeFor(e.path);
        if (!type) {
            continue;
        }
        if (const auto link = synced.constFind(e.path); link != synced.constEnd()) {
            if (link->remoteEtag != e.etag) {
                media.updateCloud(link->id, 2, e.path, e.etag, 0);
            }
            continue;
        }
        const QString rowPath = QStringLiteral("nextcloud:") + e.path;
        seen.insert(rowPath);
        const auto it = known.constFind(rowPath);
        if (it != known.constEnd() && it->remoteEtag == e.etag) {
            if (it->missingListings != 0) {
                media.updateCloud(it->id, it->source, it->remotePath, it->remoteEtag, 0);
            }
            continue;
        }
        MediaRecord r;
        r.path = rowPath;
        const int slash = e.path.lastIndexOf(QLatin1Char('/'));
        r.folder = QStringLiteral("nextcloud:") + e.path.left(slash);
        r.name = e.path.mid(slash + 1);
        r.size = e.size;
        r.mtimeMs = e.modified.isValid() ? e.modified.toMSecsSinceEpoch() : nowMs;
        r.ctimeMs = r.birthMs = r.mtimeMs;
        r.smartMs = MediaDates::smart(std::nullopt, r.name, r.mtimeMs);
        r.type = *type;
        const qint64 id = media.upsert(r);
        if (id != 0) {
            media.updateCloud(id, it != known.constEnd() ? it->source : 1, e.path, e.etag, 0);
            ++(it == known.constEnd() ? result.added : result.updated);
        }
    }
    QStringList gone;
    for (auto it = known.cbegin(); it != known.cend(); ++it) {
        if (it->source == 0 || seen.contains(it.key())) {
            continue;
        }
        if (it->missingListings + 1 >= kMissingListingsToDelete) {
            gone.append(it.key());
        } else {
            media.updateCloud(it->id, it->source, it->remotePath, it->remoteEtag, it->missingListings + 1);
        }
    }
    media.removeByPaths(gone);
    result.removed = int(gone.size());
    QSqlQuery stamp(db);
    stamp.prepare(QStringLiteral("INSERT INTO online_folders(path, last_listed_ms) VALUES (?, ?)"
                                 " ON CONFLICT(path) DO UPDATE SET last_listed_ms = excluded.last_listed_ms"));
    stamp.addBindValue(folder);
    stamp.addBindValue(nowMs);
    stamp.exec();
    db.commit();
    return result;
}

OnlineFolderRepository::RefreshResult OnlineFolderRepository::refreshAll(WebDavClient &dav, bool force, qint64 nowMs)
{
    RefreshResult total;
    bool reachable = false;
    const QStringList folders = selected();
    for (const QString &f : folders) {
        const RefreshResult r = refresh(dav, f, force, nowMs);
        total.added += r.added;
        total.updated += r.updated;
        total.removed += r.removed;
        if (r.failed) {
            total.failed = true;
            total.error = r.error;
            total.status = r.status;
        } else {
            reachable = true;
        }
    }
    if (folders.isEmpty()) {
        const DavResult probe = dav.stat(QStringLiteral("/"));
        reachable = probe.ok();
        if (!reachable) {
            total.failed = true;
            total.error = probe.error;
            total.status = probe.status;
        }
    }
    if (!reachable) {
        return total;
    }
    // rows below folders that are not selected (any more)
    MediaRepository media;
    QStringList stale;
    QSqlQuery q(Database::connection());
    if (q.exec(QStringLiteral("SELECT path, remote_path FROM media WHERE source != 0 AND remote_path IS NOT NULL"))) {
        while (q.next()) {
            const QString remote = q.value(1).toString();
            bool covered = false;
            for (const QString &f : folders) {
                covered = covered || isInside(remote, f);
            }
            if (!covered && q.value(0).toString().startsWith(QStringLiteral("nextcloud:"))) {
                stale << q.value(0).toString();
            }
        }
    }
    media.removeByPaths(stale);
    total.removed += int(stale.size());
    return total;
}
