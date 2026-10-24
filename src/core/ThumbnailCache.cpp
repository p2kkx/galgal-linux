#include "ThumbnailCache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QProcess>
#include <QSaveFile>
#include <atomic>

#include "ImageTransform.h"

namespace {
std::atomic_int s_decodes{0};
}

ThumbnailCache::ThumbnailCache(const QString &dir)
    : m_dir(dir)
{
}

int ThumbnailCache::decodeCount()
{
    return s_decodes.load();
}

QString ThumbnailCache::basePath(const MediaRecord &r) const
{
    const QByteArray key = QCryptographicHash::hash(
        QStringLiteral("%1%2%3%4").arg(r.path).arg(r.mtimeMs).arg(r.size).arg(r.orientation).toUtf8(), QCryptographicHash::Sha1).toHex();
    return m_dir + QLatin1Char('/') + QString::fromLatin1(key.left(2)) + QLatin1Char('/') + QString::fromLatin1(key);
}

QString ThumbnailCache::cachedPath(const MediaRecord &r) const
{
    return basePath(r) + QStringLiteral(".jpg");
}

QImage ThumbnailCache::placeholder(int maxEdge)
{
    QImage img(maxEdge, maxEdge, QImage::Format_RGB32);
    img.fill(QColor(0x55, 0x58, 0x5c));
    QPainter p(&img);
    p.setPen(QPen(QColor(0x90, 0x94, 0x98), maxEdge / 25.0));
    const int m = maxEdge / 3;
    p.drawRect(m, m, maxEdge - 2 * m, maxEdge - 2 * m);
    p.drawLine(m, maxEdge - m, maxEdge / 2, maxEdge / 2);
    p.drawLine(maxEdge / 2, maxEdge / 2, maxEdge - m, maxEdge - m);
    return img;
}

QImage ThumbnailCache::decodePhoto(const QString &path, int orientation, int maxEdge) const
{
    // The orientation comes from the index (EXIF or XMP), not from Qt's own auto transform, which ignores XMP.
    QImageReader reader(path);
    reader.setAutoTransform(false);
    const QSize size = reader.size();
    if (size.isValid() && qMax(size.width(), size.height()) > maxEdge) {
        reader.setScaledSize(size.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio));
    }
    return applyOrientation(reader.read(), orientation);
}

QImage ThumbnailCache::decodeVideo(const QString &path, int maxEdge) const
{
    const QString scale = QStringLiteral("scale='if(gt(iw,ih),%1,-2)':'if(gt(iw,ih),-2,%1)'").arg(maxEdge);
    for (const char *seek : {"1", "0"}) {
        QProcess p;
        p.start(QStringLiteral("ffmpeg"),
                {QStringLiteral("-v"), QStringLiteral("quiet"), QStringLiteral("-ss"), QLatin1String(seek), QStringLiteral("-i"), path,
                 QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"), scale, QStringLiteral("-c:v"),
                 QStringLiteral("mjpeg"), QStringLiteral("-f"), QStringLiteral("image2"), QStringLiteral("-")});
        if (!p.waitForFinished(20000)) {
            p.kill();
            p.waitForFinished();
            continue;
        }
        const QImage img = QImage::fromData(p.readAllStandardOutput());
        if (!img.isNull()) {
            return img;
        }
    }
    return {};
}

QImage ThumbnailCache::load(const MediaRecord &r, int maxEdge)
{
    const QString jpg = cachedPath(r);
    if (QFile::exists(jpg)) {
        const QImage cached(jpg);
        if (!cached.isNull()) {
            return cached;
        }
    }
    const QString fail = basePath(r) + QStringLiteral(".fail");
    if (QFile::exists(fail)) {
        return placeholder(maxEdge);
    }

    ++s_decodes;
    const QImage img = r.type == MediaType::Video ? decodeVideo(r.path, maxEdge) : decodePhoto(r.path, r.orientation, maxEdge);
    QDir().mkpath(QFileInfo(jpg).absolutePath());
    if (img.isNull()) {
        QFile marker(fail);
        if (marker.open(QIODevice::WriteOnly)) {
            marker.close();
        }
        return placeholder(maxEdge);
    }
    QSaveFile out(jpg);
    if (out.open(QIODevice::WriteOnly)) {
        img.save(&out, "JPEG", 85);
        out.commit();
    }
    return img;
}

void ThumbnailCache::invalidate(const MediaRecord &r)
{
    QFile::remove(cachedPath(r));
    QFile::remove(basePath(r) + QStringLiteral(".fail"));
}
