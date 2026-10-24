#include "CloudThumbnails.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSaveFile>
#include <QTemporaryFile>

#include "ImageTransform.h"
#include "MetadataReader.h"
#include "VideoThumbnails.h"

namespace {
constexpr int kJpegQuality = 75;

QString sidecarPath(const QString &remote)
{
    const int slash = remote.lastIndexOf(QLatin1Char('/'));
    return remote.left(slash + 1) + QStringLiteral(".thumb_") + remote.mid(slash + 1) + QStringLiteral(".jpg");
}
}

CloudThumbnails::CloudThumbnails(const QString &cacheDir, const QString &permanentDir, std::function<std::unique_ptr<WebDavClient>()> clientFactory)
    : m_cacheDir(cacheDir)
    , m_permanentDir(permanentDir)
    , m_factory(std::move(clientFactory))
{
}

QString CloudThumbnails::thumbPath(const QString &baseDir, const MediaRecord &row, int maxEdge) const
{
    const QByteArray key = QCryptographicHash::hash(QStringLiteral("%1|%2|%3|%4").arg(row.remotePath, row.remoteEtag).arg(row.size).arg(maxEdge).toUtf8(),
                                                    QCryptographicHash::Sha1)
                               .toHex();
    return baseDir + QStringLiteral("/thumbs/") + QString::fromLatin1(key.left(2)) + QLatin1Char('/') + QString::fromLatin1(key) + QStringLiteral(".jpg");
}

QImage CloudThumbnails::fromBytes(const QByteArray &data, const QString &name, int maxEdge) const
{
    // MetadataReader and QImageReader work on files; the extension tells Qt which plugin to use
    QDir().mkpath(m_cacheDir + QStringLiteral("/tmp"));
    QTemporaryFile tmp(m_cacheDir + QStringLiteral("/tmp/dl-XXXXXX.") + QFileInfo(name).suffix());
    if (!tmp.open() || tmp.write(data) != data.size()) {
        return {};
    }
    tmp.flush();
    QImageReader reader(tmp.fileName());
    reader.setAutoTransform(false);
    const QSize size = reader.size();
    if (size.isValid() && qMax(size.width(), size.height()) > maxEdge) {
        reader.setScaledSize(size.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio));
    }
    const QImage raw = reader.read();
    if (raw.isNull()) {
        return {};
    }
    return applyOrientation(raw, MetadataReader::read(tmp.fileName()).orientation);
}

QImage CloudThumbnails::thumbnail(const MediaRecord &row, int maxEdge)
{
    for (const QString &dir : {m_permanentDir, m_cacheDir}) {
        const QString cached = thumbPath(dir, row, maxEdge);
        if (QFileInfo::exists(cached)) {
            const QImage img(cached);
            if (!img.isNull()) {
                return img;
            }
        }
    }
    const std::unique_ptr<WebDavClient> dav = m_factory ? m_factory() : nullptr;
    if (!dav) {
        return {};
    }
    QImage img;
    if (row.type == MediaType::Video) {
        // only the sidecar is read; the video itself is never downloaded for a thumbnail
        const DavResult side = dav->get(sidecarPath(row.remotePath));
        if (side.ok()) {
            img = QImage::fromData(side.body);
            if (!img.isNull() && qMax(img.width(), img.height()) > maxEdge) {
                img = img.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        } else if (side.status == 404 && m_videos) {
            // no sidecar yet: take a frame from the stream and leave a sidecar for the next device
            img = m_videos->frameFromCloud(row, maxEdge);
            if (!img.isNull() && m_createSidecars) {
                m_videos->uploadSidecar(row, img);
            }
        }
    } else {
        const DavResult res = dav->get(row.remotePath);
        if (res.ok()) {
            img = fromBytes(res.body, row.name, maxEdge);
        }
    }
    if (img.isNull()) {
        return {}; // nothing is remembered: the next try may work
    }
    const QString target = thumbPath(m_permanent ? m_permanentDir : m_cacheDir, row, maxEdge);
    QDir().mkpath(QFileInfo(target).path());
    QSaveFile file(target);
    if (file.open(QIODevice::WriteOnly)) {
        img.save(&file, "JPEG", kJpegQuality);
        file.commit();
    }
    return img;
}

std::optional<QString> CloudThumbnails::fullFile(const MediaRecord &row)
{
    const std::unique_ptr<WebDavClient> dav = m_factory ? m_factory() : nullptr;
    if (!dav) {
        return std::nullopt;
    }
    const DavResult res = dav->get(row.remotePath);
    if (!res.ok()) {
        return std::nullopt;
    }
    QDir().mkpath(m_cacheDir + QStringLiteral("/full"));
    QTemporaryFile file(m_cacheDir + QStringLiteral("/full/XXXXXX.") + QFileInfo(row.name).suffix());
    file.setAutoRemove(false); // the caller (viewer, editor) uses the file; clear() removes them later
    if (!file.open() || file.write(res.body) != res.body.size()) {
        file.remove(); // no partial file stays behind
        return std::nullopt;
    }
    return file.fileName();
}

void CloudThumbnails::clear()
{
    QDir(m_cacheDir).removeRecursively();
    QDir(m_permanentDir + QStringLiteral("/thumbs")).removeRecursively();
}

qint64 CloudThumbnails::sizeBytes() const
{
    qint64 total = 0;
    for (const QString &dir : {m_cacheDir, m_permanentDir}) {
        QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            total += it.fileInfo().size();
        }
    }
    return total;
}
