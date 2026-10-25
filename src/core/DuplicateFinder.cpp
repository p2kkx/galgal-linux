#include "DuplicateFinder.h"

#include <QHash>
#include <QImageReader>
#include <QSqlQuery>
#include <QVariant>
#include <algorithm>
#include <vector>

#include "Database.h"
#include "PerceptualHash.h"

namespace {

bool hiddenFolder(const QString &folder)
{
    return folder.contains(QStringLiteral("/."));
}

bool excluded(const QString &folder, const QStringList &excludedFolders)
{
    for (const QString &ex : excludedFolders) {
        if (folder == ex || folder.startsWith(ex + QLatin1Char('/'))) {
            return true;
        }
    }
    return false;
}

struct UnionFind {
    QList<int> parent;
    explicit UnionFind(int n)
        : parent(n)
    {
        for (int i = 0; i < n; ++i) {
            parent[i] = i;
        }
    }
    int find(int x)
    {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    void join(int a, int b) { parent[find(a)] = find(b); }
};

}

DuplicateFinder::DuplicateFinder(ImageProvider imageFor)
    : m_imageFor(std::move(imageFor))
{
    if (!m_imageFor) {
        m_imageFor = [](const MediaRecord &r) -> std::optional<QImage> { return r.source == 1 ? std::nullopt : loadUpright(r.path); };
    }
}

std::optional<QImage> DuplicateFinder::loadUpright(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (!size.isValid() || qint64(size.width()) * size.height() > 100'000'000) {
        return std::nullopt;
    }
    QImage img = reader.read();
    if (img.isNull()) {
        return std::nullopt;
    }
    if (qMax(img.width(), img.height()) > 256) {
        img = img.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return img;
}

void DuplicateFinder::storeHash(qint64 mediaId, std::optional<quint64> hash, qint64 stamp)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("UPDATE media SET phash = :h, phash_stamp = :s WHERE id = :id"));
    q.bindValue(QStringLiteral(":h"), hash ? QVariant(qint64(*hash)) : QVariant());
    q.bindValue(QStringLiteral(":s"), stamp);
    q.bindValue(QStringLiteral(":id"), mediaId);
    q.exec();
}

int DuplicateFinder::hashMissing(std::atomic_bool *cancel, const std::function<void(int, int)> &progress)
{
    QHash<qint64, qint64> stamps;
    {
        QSqlQuery q(Database::connection());
        if (q.exec(QStringLiteral("SELECT id, phash_stamp FROM media WHERE media_type = 0 AND external = 0"))) {
            while (q.next()) {
                stamps.insert(q.value(0).toLongLong(), q.value(1).isNull() ? -1 : q.value(1).toLongLong());
            }
        }
    }
    MediaFilter filter;
    filter.type = MediaType::Photo;
    QList<MediaRecord> due;
    for (const MediaRecord &r : MediaRepository().list(SortMode::Name, filter)) {
        if (stamps.value(r.id, -1) != analysisStamp(r)) {
            due << r;
        }
    }
    int done = 0, hashed = 0;
    for (const MediaRecord &r : std::as_const(due)) {
        if (cancel && cancel->load()) {
            break;
        }
        std::optional<quint64> h;
        const auto img = m_imageFor(r);
        if (img) {
            h = PerceptualHash::dHash(*img);
        }
        if (img || r.source != 1) { // an unreachable cloud picture is tried again next time
            storeHash(r.id, h, analysisStamp(r));
        }
        if (img) {
            ++hashed;
        }
        if (progress) {
            progress(++done, int(due.size()));
        }
    }
    return hashed;
}

QList<DuplicateGroup> DuplicateFinder::groups(const QStringList &excludedFolders) const
{
    struct Item {
        qint64 id, size;
        quint64 hash;
        double aspect;
        qint64 pixels;
    };
    QList<Item> items;
    {
        QSqlQuery q(Database::connection());
        if (q.exec(QStringLiteral("SELECT id, phash, width, height, orientation, size, folder FROM media WHERE phash IS NOT NULL AND media_type = 0 AND external = 0"))) {
            while (q.next()) {
                const QString folder = q.value(6).toString();
                if (hiddenFolder(folder) || excluded(folder, excludedFolders)) {
                    continue;
                }
                int w = q.value(2).toInt(), h = q.value(3).toInt();
                if (q.value(4).toInt() >= 5) {
                    std::swap(w, h);
                }
                items.append({q.value(0).toLongLong(), q.value(5).toLongLong(), quint64(q.value(1).toLongLong()), h > 0 ? double(w) / h : 0.0, qint64(w) * h});
            }
        }
    }
    // Pigeonhole: two hashes at most 5 bits apart agree completely in at least one of 6 blocks (11/11/11/11/10/10 bits).
    static const int shifts[6] = {0, 11, 22, 33, 44, 54};
    static const int widths[6] = {11, 11, 11, 11, 10, 10};
    struct Entry {
        quint64 hash;
        int index;
    };
    std::vector<std::vector<Entry>> buckets[6]; // hash next to the index: the common "too far apart" answer never touches `items`
    for (auto &b : buckets) {
        b.resize(1u << 11);
    }
    UnionFind uf(int(items.size()));
    for (int i = 0; i < items.size(); ++i) {
        for (int b = 0; b < 6; ++b) {
            const quint32 key = quint32((items[i].hash >> shifts[b]) & ((1u << widths[b]) - 1));
            std::vector<Entry> &bucket = buckets[b][key];
            for (const Entry &e : bucket) {
                if (PerceptualHash::hamming(items[i].hash, e.hash) > kMaxBits) {
                    continue;
                }
                const int j = e.index;
                if (uf.find(i) == uf.find(j)) {
                    continue;
                }
                // cloud rows come without a size: then the hash alone decides
                const bool aspectOk = items[i].aspect <= 0 || items[j].aspect <= 0 || std::abs(items[i].aspect / items[j].aspect - 1.0) <= 0.02;
                if (aspectOk && PerceptualHash::hamming(items[i].hash, items[j].hash) <= kMaxBits) {
                    uf.join(i, j);
                }
            }
            bucket.push_back({items[i].hash, i});
        }
    }
    QHash<int, QList<int>> byRoot;
    for (int i = 0; i < items.size(); ++i) {
        byRoot[uf.find(i)].append(i);
    }
    QList<DuplicateGroup> out;
    for (const QList<int> &members : std::as_const(byRoot)) {
        if (members.size() < 2) {
            continue;
        }
        DuplicateGroup g;
        int best = members.first();
        for (const int m : members) {
            g.mediaIds << items[m].id;
            if (items[m].pixels > items[best].pixels || (items[m].pixels == items[best].pixels && items[m].size > items[best].size)) {
                best = m;
            }
        }
        std::sort(g.mediaIds.begin(), g.mediaIds.end());
        g.bestId = items[best].id;
        out.append(g);
    }
    std::sort(out.begin(), out.end(), [](const DuplicateGroup &a, const DuplicateGroup &b) {
        return a.mediaIds.size() != b.mediaIds.size() ? a.mediaIds.size() > b.mediaIds.size() : a.mediaIds.first() < b.mediaIds.first();
    });
    return out;
}
