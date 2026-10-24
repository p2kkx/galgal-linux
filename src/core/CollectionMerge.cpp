#include "CollectionMerge.h"

#include <QHash>
#include <algorithm>

namespace {

qint64 ms(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toMSecsSinceEpoch() : 0;
}

}

int CollectionMerge::newestIndex(const QList<Collection> &files)
{
    int best = -1;
    qint64 bestMs = -1;
    for (int i = 0; i < files.size(); ++i) {
        const qint64 m = ms(files[i].deleted ? files[i].deletedAt : files[i].modifiedAt);
        if (m > bestMs) {
            bestMs = m;
            best = i;
        }
    }
    return best;
}

Collection CollectionMerge::merge(const Collection &local, const Collection &remote, const MergeContext &ctx)
{
    // --- deletion ---
    if (local.deleted && remote.deleted) {
        return ms(local.deletedAt) >= ms(remote.deletedAt) ? local : remote;
    }
    if (remote.deleted) {
        // our changes after the grave win, otherwise the deletion
        if (ctx.localChangedSinceLastSync && ms(local.modifiedAt) > ms(remote.deletedAt)) {
            return local;
        }
        return remote;
    }
    if (local.deleted) {
        return ms(remote.modifiedAt) > ms(local.deletedAt) ? remote : local;
    }

    // --- both alive ---
    const bool remoteNewer = ms(remote.modifiedAt) >= ms(local.modifiedAt);
    const Collection &newer = remoteNewer ? remote : local;
    Collection out;
    out.id = local.id;
    out.name = newer.name;
    out.createdAt = ms(local.createdAt) <= ms(remote.createdAt) || remote.createdAt.isEmpty() ? local.createdAt : remote.createdAt;
    out.modifiedAt = newer.modifiedAt;
    out.modifiedBy = newer.modifiedBy;

    QHash<QString, CollectionItem> items;
    for (const Collection *c : {&local, &remote}) {
        for (const CollectionItem &i : c->items) {
            const auto it = items.constFind(i.key());
            if (it == items.constEnd() || ms(i.addedAt) > ms(it->addedAt)) {
                items.insert(i.key(), i);
            }
        }
    }
    QHash<QString, CollectionRemoved> gone;
    for (const Collection *c : {&local, &remote}) {
        for (const CollectionRemoved &r : c->removed) {
            const auto it = gone.constFind(r.key());
            if (it == gone.constEnd() || ms(r.removedAt) > ms(it->removedAt)) {
                gone.insert(r.key(), r);
            }
        }
    }

    const qint64 cutoff = ctx.now.isValid() ? ctx.now.addDays(-kTombstoneDays).toMSecsSinceEpoch() : 0;
    for (auto it = gone.begin(); it != gone.end();) {
        const auto item = items.constFind(it.key());
        if (item != items.constEnd()) {
            if (ms(it->removedAt) > ms(item->addedAt)) {
                items.erase(items.find(it.key())); // removed after it was added
            } else {
                it = gone.erase(it); // added again later: the tombstone is obsolete
                continue;
            }
        }
        if (ms(it->removedAt) < cutoff) {
            it = gone.erase(it);
            continue;
        }
        ++it;
    }

    out.items = items.values();
    std::sort(out.items.begin(), out.items.end(), [](const CollectionItem &a, const CollectionItem &b) {
        return ms(a.addedAt) != ms(b.addedAt) ? ms(a.addedAt) < ms(b.addedAt) : a.key() < b.key();
    });
    out.removed = gone.values();
    std::sort(out.removed.begin(), out.removed.end(), [](const CollectionRemoved &a, const CollectionRemoved &b) { return a.key() < b.key(); });
    return out;
}
