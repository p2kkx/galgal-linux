#include "AlbumExporter.h"

#include <KLocalizedString>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>

#include "CollectionFile.h"
#include "MediaRepository.h"

namespace {

constexpr qint64 kZipLimit = 0xffffffffLL; // no ZIP64: stay below 4 GB and 65535 entries

QString folderNameFor(const QString &albumName)
{
    return CollectionFile::fileName(albumName).chopped(QStringLiteral(".galgal.json").size());
}

quint32 crcUpdate(quint32 crc, const char *data, qint64 size)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 n = 0; n < 256; ++n) {
            quint32 c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
            }
            table[n] = c;
        }
        ready = true;
    }
    for (qint64 i = 0; i < size; ++i) {
        crc = table[(crc ^ static_cast<quint8>(data[i])) & 0xff] ^ (crc >> 8);
    }
    return crc;
}

void put16(QByteArray &b, quint16 v)
{
    b.append(char(v & 0xff));
    b.append(char(v >> 8));
}
void put32(QByteArray &b, quint32 v)
{
    for (int shift : {0, 8, 16, 24}) {
        b.append(char((v >> shift) & 0xff));
    }
}

// MS-DOS date and time of a file
void dosDateTime(const QDateTime &dt, quint16 *date, quint16 *time)
{
    const QDateTime t = dt.isValid() && dt.date().year() >= 1980 ? dt : QDateTime(QDate(1980, 1, 1), QTime(0, 0));
    *date = quint16(((t.date().year() - 1980) << 9) | (t.date().month() << 5) | t.date().day());
    *time = quint16((t.time().hour() << 11) | (t.time().minute() << 5) | (t.time().second() / 2));
}

// "name.ext" → "name (2).ext" until the name is not in `used`
QString uniqueName(const QString &name, QSet<QString> *used)
{
    const QFileInfo info(name);
    QString candidate = name;
    for (int n = 2; used->contains(candidate) && n < 10000; ++n) {
        candidate = info.completeBaseName() + QStringLiteral(" (%1)").arg(n) + (info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix());
    }
    used->insert(candidate);
    return candidate;
}

struct Source {
    QString path;
    QString name;
    bool temporary = false;
};

}

AlbumExporter::AlbumExporter(AlbumRepository &albums, CloudThumbnails *cloud)
    : m_albums(albums)
    , m_cloud(cloud)
{
}

// Resolves an album entry to a readable local file (downloading cloud pictures); nullopt + the reason as skipped/failed
static std::optional<Source> resolve(const AlbumItemInfo &item, CloudThumbnails *cloud, bool *skipped)
{
    *skipped = false;
    if (!item.available()) {
        *skipped = true;
        return std::nullopt;
    }
    const auto row = MediaRepository().get(item.mediaId);
    if (!row) {
        *skipped = true;
        return std::nullopt;
    }
    if (row->source == 1) {
        const auto file = cloud ? cloud->fullFile(*row) : std::nullopt;
        if (!file) {
            return std::nullopt;
        }
        return Source{*file, row->name, true};
    }
    if (!QFileInfo::exists(row->path)) {
        return std::nullopt;
    }
    return Source{row->path, row->name, false};
}

AlbumExporter::Result AlbumExporter::toFolder(qint64 albumId, const QString &targetDir, const Progress &progress)
{
    Result result;
    const auto album = m_albums.get(albumId);
    if (!album) {
        return result;
    }
    const QString dir = targetDir + QLatin1Char('/') + folderNameFor(album->name);
    result.path = dir;
    if (!QDir().mkpath(dir)) {
        result.error = i18n("The folder cannot be created.");
        result.failed = 1;
        return result;
    }
    QSet<QString> used;
    for (const QString &existing : QDir(dir).entryList(QDir::Files)) {
        used.insert(existing); // never overwrite what is there
    }
    const QList<AlbumItemInfo> items = m_albums.items(albumId);
    int done = 0;
    for (const AlbumItemInfo &item : items) {
        if (progress && !progress(done, int(items.size()))) {
            result.cancelled = true;
            return result;
        }
        bool skipped = false;
        const auto src = resolve(item, m_cloud, &skipped);
        if (skipped) {
            ++result.skipped;
        } else if (!src) {
            ++result.failed;
        } else {
            const QString target = dir + QLatin1Char('/') + uniqueName(src->name, &used);
            if (QFile::copy(src->path, target)) {
                QFile(target).setFileTime(QFileInfo(src->path).lastModified(), QFileDevice::FileModificationTime);
                ++result.exported;
            } else {
                ++result.failed;
            }
            if (src->temporary) {
                QFile::remove(src->path);
            }
        }
        ++done;
        if (progress && !progress(done, int(items.size())) && done < items.size()) {
            result.cancelled = true;
            return result;
        }
    }
    return result;
}

AlbumExporter::Result AlbumExporter::toZip(qint64 albumId, const QString &zipPath, const Progress &progress)
{
    Result result;
    const auto album = m_albums.get(albumId);
    if (!album) {
        return result;
    }
    result.path = zipPath;
    QSaveFile out(zipPath); // written next to the target and moved into place only when complete
    if (!out.open(QIODevice::WriteOnly)) {
        result.error = i18n("The ZIP file cannot be created.");
        result.failed = 1;
        return result;
    }
    const QString prefix = folderNameFor(album->name) + QLatin1Char('/');
    struct Central {
        QByteArray name;
        quint16 date, time;
        quint32 crc, size, offset;
    };
    QList<Central> central;
    QSet<QString> used;
    const QList<AlbumItemInfo> items = m_albums.items(albumId);
    int done = 0;
    qint64 written = 0;
    for (const AlbumItemInfo &item : items) {
        if (progress && !progress(done, int(items.size()))) {
            out.cancelWriting();
            result.cancelled = true;
            return result;
        }
        bool skipped = false;
        const auto src = resolve(item, m_cloud, &skipped);
        ++done;
        if (skipped) {
            ++result.skipped;
            continue;
        }
        if (!src) {
            ++result.failed;
            continue;
        }
        QFile in(src->path);
        const qint64 size = in.size();
        bool fine = in.open(QIODevice::ReadOnly) && size < kZipLimit && written + size < kZipLimit && central.size() < 65535;
        quint32 crc = 0xffffffffu;
        if (fine) { // first pass: the CRC has to be in the local header
            while (!in.atEnd()) {
                const QByteArray chunk = in.read(1 << 20);
                crc = crcUpdate(crc, chunk.constData(), chunk.size());
            }
            crc = ~crc;
            fine = in.seek(0);
        }
        if (!fine) {
            ++result.failed;
            if (src->temporary) {
                QFile::remove(src->path);
            }
            continue;
        }
        const QByteArray name = (prefix + uniqueName(src->name, &used)).toUtf8();
        quint16 date, time;
        dosDateTime(QFileInfo(src->path).lastModified(), &date, &time);
        QByteArray header;
        header.append("PK\x03\x04", 4);
        put16(header, 20);     // version needed
        put16(header, 0x0800); // UTF-8 names
        put16(header, 0);      // stored
        put16(header, time);
        put16(header, date);
        put32(header, crc);
        put32(header, quint32(size));
        put32(header, quint32(size));
        put16(header, quint16(name.size()));
        put16(header, 0);
        header.append(name);
        const quint32 offset = quint32(written);
        out.write(header);
        written += header.size();
        while (!in.atEnd()) {
            const QByteArray chunk = in.read(1 << 20);
            out.write(chunk);
            written += chunk.size();
        }
        central.append({name, date, time, crc, quint32(size), offset});
        ++result.exported;
        if (src->temporary) {
            QFile::remove(src->path);
        }
        if (progress && !progress(done, int(items.size())) && done < items.size()) {
            out.cancelWriting();
            result.cancelled = true;
            return result;
        }
    }
    const quint32 centralStart = quint32(written);
    QByteArray directory;
    for (const Central &c : std::as_const(central)) {
        directory.append("PK\x01\x02", 4);
        put16(directory, 20);     // made by
        put16(directory, 20);     // needed
        put16(directory, 0x0800);
        put16(directory, 0);
        put16(directory, c.time);
        put16(directory, c.date);
        put32(directory, c.crc);
        put32(directory, c.size);
        put32(directory, c.size);
        put16(directory, quint16(c.name.size()));
        put16(directory, 0);      // extra
        put16(directory, 0);      // comment
        put16(directory, 0);      // disk
        put16(directory, 0);      // internal attributes
        put32(directory, 0);      // external attributes
        put32(directory, c.offset);
        directory.append(c.name);
    }
    QByteArray end;
    end.append("PK\x05\x06", 4);
    put16(end, 0);
    put16(end, 0);
    put16(end, quint16(central.size()));
    put16(end, quint16(central.size()));
    put32(end, quint32(directory.size()));
    put32(end, centralStart);
    put16(end, 0);
    out.write(directory);
    out.write(end);
    if (!out.commit()) {
        result.error = i18n("The ZIP file could not be written.");
        result.failed += result.exported;
        result.exported = 0;
    }
    return result;
}
