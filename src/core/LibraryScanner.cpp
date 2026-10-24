#include "LibraryScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QSqlDatabase>

#include "Database.h"
#include "MediaDates.h"
#include "MediaRepository.h"
#include "MediaTypes.h"
#include "MetadataReader.h"

namespace {

constexpr int kBatchSize = 500;

bool isInside(const QString &path, const QString &folder)
{
    return path == folder || path.startsWith(folder + QLatin1Char('/'));
}

// Canonicalises roots and drops those nested inside another root.
QStringList normalizedRoots(const QStringList &roots)
{
    QStringList canonical;
    for (const QString &r : roots) {
        const QString c = QFileInfo(r).canonicalFilePath();
        if (!c.isEmpty() && QFileInfo(c).isDir() && !canonical.contains(c)) {
            canonical.append(c);
        }
    }
    QStringList out;
    for (const QString &c : canonical) {
        bool nested = false;
        for (const QString &o : canonical) {
            if (o != c && isInside(c, o)) {
                nested = true;
                break;
            }
        }
        if (!nested) {
            out.append(c);
        }
    }
    return out;
}

std::optional<MediaType> mediaTypeFor(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (MediaExtensions::photos.contains(s)) {
        return MediaType::Photo;
    }
    if (MediaExtensions::videos.contains(s)) {
        return MediaType::Video;
    }
    return std::nullopt;
}

struct Walker {
    const ScanOptions &options;
    std::atomic_bool *cancel;
    MediaRepository repo;
    ScanResult result;
    QSet<QString> seen;
    QHash<QString, MediaRecord> known;
    int pending = 0;

    bool cancelled() const { return cancel && cancel->load(); }

    void commitIfFull()
    {
        if (++pending >= kBatchSize) {
            QSqlDatabase db = Database::connection();
            db.commit();
            db.transaction();
            pending = 0;
        }
    }

    void walk(const QString &dir)
    {
        if (cancelled()) {
            return;
        }
        const QFileInfoList entries = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &fi : entries) {
            if (cancelled()) {
                return;
            }
            if (options.hideHidden && fi.fileName().startsWith(QLatin1Char('.'))) {
                continue;
            }
            const QString path = fi.absoluteFilePath();
            if (fi.isSymLink() && fi.isDir()) {
                continue;
            }
            if (fi.isDir()) {
                bool excluded = false;
                for (const QString &ex : options.excludedFolders) {
                    if (isInside(path, QDir::cleanPath(ex))) {
                        excluded = true;
                        break;
                    }
                }
                if (!excluded) {
                    walk(path);
                }
                continue;
            }
            const auto type = mediaTypeFor(fi.suffix());
            if (!type || seen.contains(path)) {
                continue;
            }
            visit(fi, *type);
        }
    }

    void visit(const QFileInfo &fi, MediaType type)
    {
        const QString path = fi.absoluteFilePath();
        seen.insert(path);
        if (!fi.exists()) { // vanished since listing
            seen.remove(path);
            return;
        }
        if (!fi.isReadable()) {
            ++result.failed;
            return;
        }
        const qint64 size = fi.size();
        const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
        const qint64 ctime = fi.metadataChangeTime().toMSecsSinceEpoch();
        const auto it = known.constFind(path);
        const bool isKnown = it != known.constEnd();
        if (isKnown && it->size == size && it->mtimeMs == mtime && it->ctimeMs == ctime) {
            return;
        }
        const ImageMetadata meta = type == MediaType::Photo ? MetadataReader::read(path) : MetadataReader::readVideo(path);
        MediaRecord r;
        r.path = path;
        r.folder = fi.absolutePath();
        r.name = fi.fileName();
        r.size = size;
        r.mtimeMs = mtime;
        r.ctimeMs = ctime;
        const QDateTime birth = fi.birthTime();
        r.birthMs = birth.isValid() ? birth.toMSecsSinceEpoch() : mtime;
        r.exifTakenMs = meta.exifTakenMs;
        r.smartMs = MediaDates::smart(meta.exifTakenMs, r.name, mtime);
        r.width = meta.width;
        r.height = meta.height;
        r.orientation = meta.orientation;
        r.type = type;
        r.durationMs = meta.durationMs;
        r.lat = meta.lat;
        r.lon = meta.lon;
        if (repo.upsert(r) == 0) {
            ++result.failed;
            return;
        }
        ++(isKnown ? result.updated : result.added);
        commitIfFull();
    }
};

}

ScanResult LibraryScanner::scanRoots(const QStringList &roots, const ScanOptions &options, std::atomic_bool *cancel)
{
    Walker w{options, cancel, {}, {}, {}, {}, 0};
    QSqlDatabase db = Database::connection();
    db.transaction();
    for (const QString &root : roots) {
        w.known = w.repo.byFolderPrefix(root);
        w.seen.clear();
        w.walk(root);
        if (w.cancelled()) {
            break;
        }
        QStringList gone;
        for (auto it = w.known.cbegin(); it != w.known.cend(); ++it) {
            if (!w.seen.contains(it.key())) {
                gone.append(it.key());
            }
        }
        w.repo.removeByPaths(gone);
        w.result.removed += gone.size();
    }
    db.commit();
    return w.result;
}

ScanResult LibraryScanner::scan(const ScanOptions &options, std::atomic_bool *cancel)
{
    return scanRoots(normalizedRoots(options.roots), options, cancel);
}

ScanResult LibraryScanner::scanFolder(const QString &folder, const ScanOptions &options)
{
    const QString canonical = QFileInfo(folder).canonicalFilePath();
    if (canonical.isEmpty()) {
        // folder is gone: drop everything that was below it
        const QStringList roots = normalizedRoots(options.roots);
        ScanResult r;
        MediaRepository repo;
        QStringList gone;
        for (const QString &root : roots) {
            if (isInside(QDir::cleanPath(folder), root)) {
                for (const auto &rec : repo.byFolderPrefix(QDir::cleanPath(folder))) {
                    gone.append(rec.path);
                }
            }
        }
        repo.removeByPaths(gone);
        r.removed = gone.size();
        return r;
    }
    return scanRoots({canonical}, options, nullptr);
}
