#include "CollectionSync.h"

#include <KLocalizedString>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QSqlQuery>
#include <QTimeZone>
#include <algorithm>

#include "CollectionMerge.h"
#include "Database.h"

namespace {

const QString kExt = QStringLiteral(".galgal.json");
constexpr int kMaxRounds = 5;

QString iso(qint64 ms)
{
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()).toString(Qt::ISODateWithMs);
}

qint64 msOf(const QString &isoString)
{
    const QDateTime dt = QDateTime::fromString(isoString, Qt::ISODate);
    return dt.isValid() ? dt.toMSecsSinceEpoch() : 0;
}

QString localKey(const QString &device, const QString &name, qint64 size)
{
    return QStringLiteral("local:%1:%2|%3").arg(device, name).arg(size);
}

// "local:<device>:<name>|<size>"
bool parseLocalKey(const QString &key, QString *device, QString *name, qint64 *size)
{
    if (!key.startsWith(QStringLiteral("local:"))) {
        return false;
    }
    const int colon = key.indexOf(QLatin1Char(':'), 6);
    const int bar = key.lastIndexOf(QLatin1Char('|'));
    if (colon < 0 || bar < colon) {
        return false;
    }
    *device = key.mid(6, colon - 6);
    *name = key.mid(colon + 1, bar - colon - 1);
    *size = key.mid(bar + 1).toLongLong();
    return true;
}

// What this device knows about its pictures
class DbIndex : public MediaIndexView
{
public:
    QList<MediaCandidate> byRemotePath(const QString &remote) const override
    {
        return query(QStringLiteral("remote_path = ?"), {remote});
    }
    QList<MediaCandidate> byNameSize(const QString &name, qint64 size) const override
    {
        return query(QStringLiteral("name = ? AND size = ?"), {name, size});
    }

private:
    static QList<MediaCandidate> query(const QString &where, const QVariantList &binds)
    {
        QSqlQuery q(Database::connection());
        q.prepare(QStringLiteral("SELECT id, name, size, exif_taken_ms, remote_path, source FROM media WHERE ") + where);
        for (const QVariant &b : binds) {
            q.addBindValue(b);
        }
        QList<MediaCandidate> out;
        if (q.exec()) {
            while (q.next()) {
                MediaCandidate c;
                c.id = q.value(0).toLongLong();
                c.name = q.value(1).toString();
                c.size = q.value(2).toLongLong();
                if (!q.value(3).isNull()) {
                    c.takenAt = QDateTime::fromMSecsSinceEpoch(q.value(3).toLongLong()).toString(Qt::ISODate);
                }
                c.remotePath = q.value(4).toString();
                c.source = q.value(5).toInt();
                out.append(c);
            }
        }
        return out;
    }
};

}

CollectionSync::CollectionSync(WebDavClient &dav, AlbumRepository &albums, const QString &collectionsDir, const QString &deviceName)
    : m_dav(dav)
    , m_albums(albums)
    , m_dir(collectionsDir)
    , m_device(deviceName)
{
}

bool CollectionSync::failed(const DavResult &r, Result &res) const
{
    if (r.ok() || r.status == 207) {
        return false;
    }
    if (r.status == 0) {
        res.offline = true;
    } else if (r.unauthorized()) {
        res.unauthorized = true;
    }
    res.error = r.error.isEmpty() ? i18n("The server answered with HTTP %1", r.status) : r.error;
    return true;
}

Collection CollectionSync::toCollection(const Album &album) const
{
    Collection c;
    c.id = album.uuid;
    if (album.deleted) {
        c.deleted = true;
        c.deletedAt = iso(album.deletedMs);
        return c;
    }
    c.name = album.name;
    c.createdAt = iso(album.createdMs);
    c.modifiedAt = iso(album.modifiedMs);
    c.modifiedBy = m_device;
    for (const AlbumItemInfo &i : m_albums.items(album.id)) {
        CollectionItem ci;
        ci.path = i.localOnlyDevice.isEmpty() ? CollectionFile::relativePath(m_dir, i.key) : QString();
        ci.name = i.name;
        ci.size = i.size;
        ci.takenAt = i.takenAt;
        ci.addedAt = iso(i.addedMs);
        ci.localOnlyDevice = i.localOnlyDevice;
        c.items.append(ci);
    }
    for (const AlbumRemovedInfo &r : m_albums.removedOf(album.id)) {
        CollectionRemoved cr;
        QString device, name;
        qint64 size = 0;
        if (parseLocalKey(r.key, &device, &name, &size)) {
            cr.device = device;
            cr.name = name;
            cr.size = size;
        } else {
            cr.path = CollectionFile::relativePath(m_dir, r.key);
        }
        cr.removedAt = iso(r.removedMs);
        c.removed.append(cr);
    }
    return c;
}

void CollectionSync::applyToDb(qint64 albumId, const Collection &merged)
{
    const DbIndex index;
    QList<AlbumItemInfo> items;
    for (const CollectionItem &ci : merged.items) {
        AlbumItemInfo info;
        info.name = ci.name;
        info.size = ci.size;
        info.takenAt = ci.takenAt;
        info.addedMs = msOf(ci.addedAt) > 0 ? msOf(ci.addedAt) : QDateTime::currentMSecsSinceEpoch();
        info.localOnlyDevice = ci.localOnlyDevice;
        info.relPath = ci.path;
        const CollectionFile::Match m = CollectionFile::match(ci, m_dir, index, m_device);
        info.mediaId = m.mediaId;
        if (!ci.localOnlyDevice.isEmpty()) {
            info.key = localKey(ci.localOnlyDevice, ci.name, ci.size);
        } else {
            const QString healed = CollectionFile::healedPath(ci, m, m_dir, index);
            info.key = CollectionFile::resolvePath(m_dir, healed.isEmpty() ? ci.path : healed);
        }
        items.append(info);
    }
    QList<AlbumRemovedInfo> removed;
    for (const CollectionRemoved &r : merged.removed) {
        removed.append({r.path.isEmpty() ? localKey(r.device, r.name, r.size) : CollectionFile::resolvePath(m_dir, r.path), msOf(r.removedAt)});
    }
    m_albums.replaceContents(albumId, merged.name, msOf(merged.modifiedAt), items, removed);
}

bool CollectionSync::sameContent(const Collection &a, const Collection &b)
{
    if (a.deleted != b.deleted) {
        return false;
    }
    if (a.deleted) {
        return true;
    }
    const auto keysOf = [](const Collection &c) {
        QSet<QString> k;
        for (const auto &i : c.items) {
            k.insert(i.key());
        }
        for (const auto &r : c.removed) {
            k.insert(QStringLiteral("removed:") + r.key());
        }
        return k;
    };
    return a.name == b.name && keysOf(a) == keysOf(b);
}

void CollectionSync::reconcile(const RemoteFile &remote, Result &res)
{
    const Collection &r = remote.collection;
    auto local = m_albums.findByUuid(r.id);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (r.deleted) {
        const qint64 age = now - msOf(r.deletedAt);
        if (age > qint64(CollectionMerge::kTombstoneDays) * 24 * 3600 * 1000) {
            m_dav.remove(m_dir + QLatin1Char('/') + remote.name);
            m_existingNames.remove(remote.name);
            if (local) {
                m_albums.purge(local->id);
            }
            return;
        }
    }
    if (!local) {
        if (r.deleted) {
            return; // nothing to forget
        }
        const qint64 id = m_albums.createRemote(r.id, r.name, msOf(r.createdAt), msOf(r.modifiedAt));
        applyToDb(id, r);
        if (sameContent(toCollection(*m_albums.get(id)), r)) {
            m_albums.markClean(id, remote.etag, remote.name);
        } else { // entries were healed: the corrected paths go back into the file
            m_albums.setRemote(id, remote.etag, remote.name);
            m_albums.setDirty(id, true);
        }
        ++res.pulled;
        return;
    }
    if (r.deleted && local->deleted) {
        m_albums.markClean(local->id, remote.etag, remote.name);
        return;
    }
    const Collection mine = toCollection(*local);
    MergeContext ctx;
    ctx.now = QDateTime::currentDateTimeUtc();
    ctx.device = m_device;
    ctx.localChangedSinceLastSync = local->dirty;
    const Collection merged = CollectionMerge::merge(mine, r, ctx);
    if (merged.deleted) {
        if (!local->deleted) {
            m_albums.setDeleted(local->id, msOf(merged.deletedAt));
            ++res.deleted;
        }
        if (r.deleted) {
            m_albums.markClean(local->id, remote.etag, remote.name);
        } else {
            m_albums.setRemote(local->id, remote.etag, remote.name); // our grave still has to be written over the file
            m_albums.setDirty(local->id, true);
        }
        return;
    }
    if (!sameContent(mine, merged)) {
        ++res.pulled;
    }
    applyToDb(local->id, merged);
    const Album after = *m_albums.get(local->id);
    if (sameContent(toCollection(after), r)) {
        m_albums.markClean(local->id, remote.etag, remote.name);
    } else {
        m_albums.setRemote(local->id, remote.etag, remote.name);
        m_albums.setDirty(local->id, true);
        ++res.merged;
    }
}

QString CollectionSync::uniqueFileName(const QString &desired)
{
    const QString stem = desired.chopped(kExt.size());
    for (int n = 1; n < 1000; ++n) {
        const QString name = n == 1 ? desired : stem + QStringLiteral(" (%1)").arg(n) + kExt;
        if (!m_existingNames.contains(name)) {
            return name;
        }
    }
    return desired;
}

void CollectionSync::push(qint64 albumId, Result &res)
{
    for (int round = 0; round < kMaxRounds; ++round) {
        const auto album = m_albums.get(albumId);
        if (!album || !album->dirty) {
            return;
        }
        const Collection c = toCollection(*album);
        const QByteArray json = CollectionFile::toJson(c);
        QString file = album->remoteFile;
        if (album->deleted && file.isEmpty()) {
            m_albums.purge(albumId); // never written, nobody knows it
            return;
        }
        // a rename (not a collision suffix) is a new file plus the removal of the old one
        const QString desired = CollectionFile::fileName(album->name);
        const auto baseOf = [](QString name) {
            static const QRegularExpression suffix(QStringLiteral(" \\(\\d+\\)(\\.galgal\\.json)$"));
            return name.replace(suffix, QStringLiteral("\\1"));
        };
        const bool rename = !album->deleted && !file.isEmpty() && baseOf(file) != desired;
        const QString oldFile = rename ? file : QString();
        const bool isNew = file.isEmpty() || rename;
        if (isNew) {
            file = uniqueFileName(desired);
        }
        const DavResult put = m_dav.put(m_dir + QLatin1Char('/') + file, json, std::nullopt, isNew ? QString() : album->etag, isNew);
        if (put.status == 412 || (!isNew && (put.status == 404 || put.status == 409))) {
            ++res.conflicts412;
            if (isNew) {
                m_existingNames.insert(file); // somebody was faster with this name: next round picks another
                continue;
            }
            // reload the server's version and merge
            const DavResult get = m_dav.get(m_dir + QLatin1Char('/') + file);
            if (get.status == 404) {
                m_albums.setRemote(albumId, {}, {}); // the file is gone: write it anew
                continue;
            }
            if (failed(get, res)) {
                return;
            }
            const auto parsed = CollectionFile::fromJson(get.body, nullptr);
            if (!parsed) {
                res.error = i18n("The album file on the server cannot be read.");
                return;
            }
            const DavResult st = m_dav.stat(m_dir + QLatin1Char('/') + file);
            reconcile({file, st.ok() ? st.etag : get.etag, *parsed}, res);
            continue;
        }
        if (failed(put, res)) {
            return;
        }
        m_existingNames.insert(file);
        m_albums.markClean(albumId, put.etag, file);
        if (!oldFile.isEmpty()) {
            m_dav.remove(m_dir + QLatin1Char('/') + oldFile); // if this fails the duplicate id is resolved by the next sync
            m_existingNames.remove(oldFile);
        }
        ++res.pushed;
        return;
    }
    res.error = res.error.isEmpty() ? i18n("The album could not be synchronised after several attempts.") : res.error;
}

CollectionSync::Result CollectionSync::syncAll()
{
    Result res;
    m_existingNames.clear();
    if (failed(m_dav.mkcolRecursive(m_dir), res)) {
        return res;
    }
    DavResult listing;
    const QList<DavEntry> entries = m_dav.list(m_dir, &listing);
    if (failed(listing, res)) {
        return res;
    }
    QHash<QString, Album> byFile;
    for (const Album &a : m_albums.allIncludingDeleted()) {
        if (!a.remoteFile.isEmpty()) {
            byFile.insert(a.remoteFile, a);
        }
    }
    QList<RemoteFile> remotes;
    for (const DavEntry &e : entries) {
        const QString name = e.path.mid(e.path.lastIndexOf(QLatin1Char('/')) + 1);
        m_existingNames.insert(name);
        if (e.isDir || !name.endsWith(kExt)) {
            continue;
        }
        const auto known = byFile.constFind(name);
        if (known != byFile.constEnd() && known->etag == e.etag && !known->dirty) {
            continue; // unchanged and nothing to send
        }
        const DavResult get = m_dav.get(e.path);
        if (failed(get, res)) {
            return res;
        }
        if (const auto parsed = CollectionFile::fromJson(get.body, nullptr)) {
            remotes.append({name, e.etag, *parsed});
        } // not ours / broken: left alone, never overwritten
    }
    // several files with one id: the newest wins, the others are removed afterwards
    QHash<QString, QList<int>> byId;
    for (int i = 0; i < remotes.size(); ++i) {
        byId[remotes[i].collection.id].append(i);
    }
    QStringList losers;
    for (auto it = byId.cbegin(); it != byId.cend(); ++it) {
        QList<Collection> same;
        for (const int i : it.value()) {
            same.append(remotes[i].collection);
        }
        const int winner = CollectionMerge::newestIndex(same);
        for (int k = 0; k < it.value().size(); ++k) {
            if (k == winner) {
                reconcile(remotes[it.value()[k]], res);
            } else {
                losers << remotes[it.value()[k]].name;
            }
        }
    }
    for (const QString &name : std::as_const(losers)) {
        m_dav.remove(m_dir + QLatin1Char('/') + name);
        m_existingNames.remove(name);
    }
    for (const qint64 id : m_albums.dirtyAlbums()) {
        push(id, res);
        if (res.offline || res.unauthorized) {
            break;
        }
    }
    return res;
}

CollectionSync::Result CollectionSync::syncAlbum(qint64)
{
    return syncAll();
}
