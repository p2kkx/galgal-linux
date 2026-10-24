#include "LibraryScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>

#include "CloudLinker.h"
#include "Database.h"
#include "MediaDates.h"
#include "MediaRepository.h"
#include "MediaTypes.h"
#include "MetadataReader.h"
#include "TagRepository.h"
#include "XmpTags.h"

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
    QStringList unreadableDirs;
    int rootEntries = 0; // entries found directly in the folder being scanned
    TagRepository tags;
    CloudLinker linker;
    struct Pending {
        MediaRecord record;
        bool isNew;
        std::optional<XmpTagData> xmp; // only for photos of formats we write tags to
    };
    QList<Pending> pending;

    bool cancelled() const { return cancel && cancel->load(); }

    // Writes in short transactions: metadata is read outside of them, so the SQLite write lock is
    // never held while exiv2/ffprobe run and UI writes (favorites, rotation, trash) are not starved.
    void flush()
    {
        if (pending.isEmpty()) {
            return;
        }
        QSqlDatabase db = Database::connection();
        db.transaction();
        for (const Pending &p : std::as_const(pending)) {
            const qint64 id = repo.upsert(p.record);
            if (id == 0) {
                ++result.failed;
            } else {
                ++(p.isNew ? result.added : result.updated);
                if (p.xmp) {
                    applyXmp(id, p.record.path, *p.xmp);
                }
                if (linker.active()) {
                    linker.link(id, p.record.path);
                }
            }
        }
        db.commit();
        pending.clear();
    }

    // The file is the truth for MANUAL tags, unless a write to it is still queued: then the database is newer.
    // AUTO tags found in the file are added; AUTO tags that only exist in the database stay.
    void applyXmp(qint64 id, const QString &path, const XmpTagData &xmp)
    {
        tags.replacePeople(id, xmp.faceNames);
        QSqlQuery queued(Database::connection());
        queued.prepare(QStringLiteral("SELECT 1 FROM write_queue WHERE media_path = ?"));
        queued.addBindValue(path);
        if (queued.exec() && queued.next()) {
            return;
        }
        QStringList manual = XmpTags::manualTags(xmp);
        if (!options.writeTagsToFiles) {
            for (const MediaTag &t : tags.tagsOf(id)) {
                if (t.source == TagSource::Manual && !manual.contains(t.name, Qt::CaseInsensitive)) {
                    manual << t.name;
                }
            }
        }
        tags.replaceManual(id, manual);
        QList<MediaTag> autos;
        QSet<QString> fromFile;
        for (const XmpGalgalTag &t : xmp.galgalTags) {
            if (t.confidence && !fromFile.contains(t.label.toCaseFolded())) {
                fromFile.insert(t.label.toCaseFolded());
                autos.append({t.label, {}, TagSource::Auto, t.confidence, t.appVersion});
            }
        }
        for (const MediaTag &t : tags.tagsOf(id)) {
            if (t.source == TagSource::Auto && !fromFile.contains(t.name.toCaseFolded())) {
                autos.append(t);
            }
        }
        tags.replaceAuto(id, autos);
    }

    void walk(const QString &dir, bool isRoot)
    {
        if (cancelled()) {
            return;
        }
        if (!QFileInfo(dir).isReadable() || !QFileInfo(dir).isExecutable()) {
            unreadableDirs.append(dir);
            return;
        }
        const QFileInfoList entries = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        if (isRoot) {
            rootEntries = entries.size();
        }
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
                    walk(path, false);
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
            if (linker.active() && it->source == 0) {
                linker.link(it->id, path); // the sync folder was set up after this file was indexed
            }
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
        std::optional<XmpTagData> xmp;
        if (type == MediaType::Photo && XmpTags::supportsWriting(path)) {
            xmp = XmpTags::read(path);
            if (!xmp->ok) {
                xmp.reset(); // unreadable right now: keep what the database knows
            }
        }
        pending.append({r, !isKnown, xmp});
        if (pending.size() >= kBatchSize) {
            flush();
        }
    }

    // hidden, not deleted: favourites and tags must survive an exclusion
    bool underExcluded(const QString &path) const
    {
        for (const QString &ex : options.excludedFolders) {
            if (isInside(path, QDir::cleanPath(ex))) {
                return true;
            }
        }
        return false;
    }

    bool underUnreadable(const QString &path) const
    {
        for (const QString &d : unreadableDirs) {
            if (isInside(path, d)) {
                return true;
            }
        }
        return false;
    }
};

}

// protectEmptyRoot: a root folder that lists nothing at all (e.g. an unmounted drive's mount point) must not
// make the whole library look deleted.
ScanResult LibraryScanner::scanRoots(const QStringList &roots, const ScanOptions &options, std::atomic_bool *cancel, bool protectEmptyRoot)
{
    Walker w{options, cancel, {}, {}, {}, {}, {}, 0, {}, CloudLinker(options.syncFolders), {}};
    for (const QString &root : roots) {
        w.known = w.repo.byFolderPrefix(root);
        w.seen.clear();
        w.unreadableDirs.clear();
        w.rootEntries = 0;
        w.walk(root, true);
        w.flush();
        if (w.cancelled()) {
            break;
        }
        if (protectEmptyRoot && w.rootEntries == 0 && !w.known.isEmpty()) {
            continue;
        }
        QList<MediaRecord> goneRows;
        for (auto it = w.known.cbegin(); it != w.known.cend(); ++it) {
            if (!w.seen.contains(it.key()) && !w.underUnreadable(it.key()) && !w.underExcluded(it.key())) {
                goneRows.append(it.value());
            }
        }
        QSqlDatabase db = Database::connection();
        db.transaction();
        const int goneCount = int(goneRows.size());
        QStringList gone;
        for (const MediaRecord &r : w.linker.unlink(goneRows)) {
            gone.append(r.path);
        }
        w.repo.removeByPaths(gone);
        db.commit();
        w.result.removed += goneCount;
    }
    return w.result;
}

ScanResult LibraryScanner::scan(const ScanOptions &options, std::atomic_bool *cancel)
{
    const QStringList roots = normalizedRoots(options.roots);
    ScanResult result = scanRoots(roots, options, cancel, true);
    if (cancel && cancel->load()) {
        return result;
    }
    // Rows of folders that are no longer library roots are purged, but only when every configured root is
    // reachable: otherwise a missing drive could be mistaken for a removed root.
    bool allReachable = !options.roots.isEmpty();
    for (const QString &r : options.roots) {
        allReachable = allReachable && QFileInfo(r).isDir() && QFileInfo(r).isReadable();
    }
    if (allReachable) {
        MediaRepository repo;
        QSqlDatabase db = Database::connection();
        db.transaction();
        for (const QString &folder : repo.allFolders()) {
            if (folder.startsWith(QLatin1String("nextcloud:"))) {
                continue; // cloud rows belong to the online folders, not to a library root
            }
            bool inside = false;
            for (const QString &root : roots) {
                inside = inside || isInside(folder, root);
            }
            if (!inside) {
                result.removed += repo.removeFolderTree(folder);
            }
        }
        db.commit();
    }
    return result;
}

ScanResult LibraryScanner::scanFolder(const QString &folder, const ScanOptions &options)
{
    const QStringList roots = normalizedRoots(options.roots);
    const QString canonical = QFileInfo(folder).canonicalFilePath();
    const auto insideRoot = [&roots](const QString &p) {
        for (const QString &root : roots) {
            if (isInside(p, root)) {
                return true;
            }
        }
        return false;
    };
    if (canonical.isEmpty()) {
        // folder is gone: forget what was below it, unless it is a root itself (drive unplugged)
        const QString clean = QDir::cleanPath(folder);
        ScanResult r;
        if (roots.contains(clean) || !insideRoot(clean)) {
            return r;
        }
        MediaRepository repo;
        r.removed = repo.removeFolderTree(clean);
        return r;
    }
    if (!insideRoot(canonical)) {
        return {};
    }
    for (const QString &ex : options.excludedFolders) {
        if (isInside(canonical, QDir::cleanPath(ex))) {
            return {};
        }
    }
    return scanRoots({canonical}, options, nullptr, roots.contains(canonical));
}
