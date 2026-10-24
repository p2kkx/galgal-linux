#include "AlbumUploader.h"

#include <KLocalizedString>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

#include "CollectionFile.h"

namespace {

// The album name as a folder name (same rules as the album file name, without the extension)
QString folderName(const QString &albumName)
{
    const QString file = CollectionFile::fileName(albumName);
    return file.chopped(QStringLiteral(".galgal.json").size());
}

}

AlbumUploader::AlbumUploader(WebDavClient &dav, AlbumRepository &albums, MediaRepository &media, const QString &uploadsDir)
    : m_dav(dav)
    , m_albums(albums)
    , m_media(media)
    , m_uploadsDir(uploadsDir.endsWith(QLatin1Char('/')) ? uploadsDir.chopped(1) : uploadsDir)
{
}

AlbumUploader::Result AlbumUploader::add(qint64 albumId, const QList<qint64> &mediaIds, Decision decision)
{
    Result result;
    const auto album = m_albums.get(albumId);
    if (!album) {
        return result;
    }
    const QString dir = m_uploadsDir + QLatin1Char('/') + folderName(album->name);
    bool dirReady = false;
    QHash<QString, qint64> existing; // name → size in the album's upload folder
    for (const qint64 id : mediaIds) {
        const auto row = m_media.get(id);
        if (!row) {
            continue;
        }
        if (!isLocalOnly(*row)) {
            m_albums.addMedia(albumId, {id});
            continue;
        }
        if (decision == Decision::LocalOnly) {
            m_albums.addMedia(albumId, {id});
            ++result.linkedLocalOnly;
            continue;
        }
        const auto fail = [&result](const QString &message) {
            ++result.failed;
            result.errors << message;
        };
        QFile file(row->path);
        if (!file.open(QIODevice::ReadOnly)) {
            fail(i18n("%1 cannot be read.", row->name));
            continue;
        }
        const QByteArray data = file.readAll();
        file.close();
        if (!dirReady) {
            const DavResult mk = m_dav.mkcolRecursive(dir);
            if (!mk.ok()) {
                fail(mk.error.isEmpty() ? i18n("The upload folder cannot be created.") : mk.error);
                continue;
            }
            DavResult listing;
            for (const DavEntry &e : m_dav.list(dir, &listing)) {
                existing.insert(e.path.mid(e.path.lastIndexOf(QLatin1Char('/')) + 1), e.size);
            }
            if (listing.status != 207) {
                fail(listing.error.isEmpty() ? i18n("The upload folder cannot be read.") : listing.error);
                continue;
            }
            dirReady = true;
        }
        // same name and size: this picture is there already; otherwise the first free "name (n).ext"
        const QFileInfo info(row->name);
        QString name = row->name;
        QString etag;
        bool reused = false;
        for (int n = 2; n < 1000; ++n) {
            const auto hit = existing.constFind(name);
            if (hit == existing.constEnd()) {
                break;
            }
            if (hit.value() == data.size()) {
                reused = true;
                break;
            }
            name = info.completeBaseName() + QStringLiteral(" (%1).").arg(n) + info.suffix();
        }
        const QString remote = dir + QLatin1Char('/') + name;
        if (!reused) {
            const DavResult up = m_dav.put(remote, data, QDateTime::fromMSecsSinceEpoch(row->mtimeMs, QTimeZone::utc()), {}, true);
            if (!up.ok()) {
                fail(up.error.isEmpty() ? i18n("%1 could not be uploaded.", row->name) : up.error);
                continue;
            }
            etag = up.etag;
            existing.insert(name, data.size());
        }
        m_media.updateCloud(id, 2, remote, etag, 0);
        m_albums.addMedia(albumId, {id});
        ++result.uploaded;
    }
    return result;
}
