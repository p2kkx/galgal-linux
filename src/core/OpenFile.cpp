#include "OpenFile.h"

#include <KLocalizedString>
#include <QDir>
#include <QFileInfo>
#include <QUrl>

#include "MediaDates.h"
#include "MediaRepository.h"
#include "MediaTypes.h"
#include "MetadataReader.h"

namespace {
std::optional<MediaType> typeOf(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    if (MediaExtensions::photos.contains(s)) {
        return MediaType::Photo;
    }
    if (MediaExtensions::videos.contains(s)) {
        return MediaType::Video;
    }
    return std::nullopt;
}
}

QStringList OpenFile::resolveArguments(const QStringList &args, const QString &cwd)
{
    QStringList out;
    for (const QString &a : args) {
        if (a.startsWith(QLatin1Char('-'))) {
            continue;
        }
        QString path = a;
        if (a.startsWith(QLatin1String("file://"))) {
            path = QUrl(a).toLocalFile();
        }
        const QFileInfo fi = QFileInfo(path).isAbsolute() ? QFileInfo(path) : QFileInfo(QDir(cwd).filePath(path));
        if (fi.isFile() && typeOf(fi.absoluteFilePath()) && !out.contains(fi.absoluteFilePath())) {
            out << fi.absoluteFilePath();
        }
    }
    return out;
}

OpenFile::Opened OpenFile::prepare(const QString &path)
{
    Opened o;
    const QFileInfo fi(path);
    const auto type = typeOf(path);
    if (!fi.isFile()) {
        o.error = i18n("The file does not exist.");
        return o;
    }
    if (!type) {
        o.error = i18n("This is not a picture or video that galgal can open.");
        return o;
    }
    const QString abs = fi.absoluteFilePath();
    MediaRepository repo;
    o.folder = fi.absolutePath();
    const QHash<QString, MediaRecord> inFolder = repo.byFolderPrefix(o.folder);
    if (const auto it = inFolder.constFind(abs); it != inFolder.constEnd()) {
        o.mediaId = it->id;
        o.known = !repo.get(it->id) ? false : true;
        // a leftover temporary row of the same file is a known one for this purpose
        return o;
    }
    repo.removeExternal(); // the previous temporary picture
    const ImageMetadata meta = *type == MediaType::Photo ? MetadataReader::read(abs) : MetadataReader::readVideo(abs);
    MediaRecord r;
    r.path = abs;
    r.folder = o.folder;
    r.name = fi.fileName();
    r.size = fi.size();
    r.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
    r.ctimeMs = r.birthMs = r.mtimeMs;
    r.exifTakenMs = meta.exifTakenMs;
    r.smartMs = MediaDates::smart(meta.exifTakenMs, r.name, r.mtimeMs);
    r.width = meta.width;
    r.height = meta.height;
    r.orientation = meta.orientation;
    r.type = *type;
    r.durationMs = meta.durationMs;
    r.lat = meta.lat;
    r.lon = meta.lon;
    o.mediaId = repo.upsert(r);
    if (o.mediaId == 0) {
        o.error = i18n("The file could not be opened.");
        return o;
    }
    repo.markExternal(o.mediaId);
    o.known = false;
    return o;
}

void OpenFile::clearExternal()
{
    MediaRepository().removeExternal();
}
