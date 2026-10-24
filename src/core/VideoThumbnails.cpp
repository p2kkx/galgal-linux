#include "VideoThumbnails.h"

#include <QBuffer>
#include <QEventLoop>
#include <QProcess>
#include <QTimer>

namespace {

QByteArray runFfmpeg(const QStringList &args, int timeoutMs)
{
    QProcess p;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool timedOut = false;
    QObject::connect(&p, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&p, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&] {
        timedOut = true;
        loop.quit();
    });
    p.start(QStringLiteral("ffmpeg"), args);
    timeout.start(timeoutMs);
    if (p.state() != QProcess::NotRunning) {
        loop.exec();
    }
    if (timedOut || p.state() != QProcess::NotRunning) {
        p.kill();
        p.waitForFinished(2000);
        return {};
    }
    return p.exitStatus() == QProcess::NormalExit ? p.readAllStandardOutput() : QByteArray();
}

}

VideoThumbnails::VideoThumbnails(CloudVideoProxy *proxy, std::function<std::unique_ptr<WebDavClient>()> clientFactory)
    : m_proxy(proxy)
    , m_factory(std::move(clientFactory))
{
}

QString VideoThumbnails::sidecarPath(const QString &remote)
{
    const int slash = remote.lastIndexOf(QLatin1Char('/'));
    return remote.left(slash + 1) + QStringLiteral(".thumb_") + remote.mid(slash + 1) + QStringLiteral(".jpg");
}

QImage VideoThumbnails::frameFromFile(const QString &source, int maxEdge)
{
    // long edge = maxEdge (small videos are scaled up too, like the grid tiles of M1 expect)
    const QString scale = QStringLiteral("scale='if(gt(iw,ih),%1,-2)':'if(gt(iw,ih),-2,%1)'").arg(maxEdge);
    for (const char *seek : {"1", "0"}) {
        const QByteArray out = runFfmpeg({QStringLiteral("-v"), QStringLiteral("quiet"), QStringLiteral("-ss"), QLatin1String(seek), QStringLiteral("-i"), source,
                                          QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"), scale, QStringLiteral("-c:v"),
                                          QStringLiteral("mjpeg"), QStringLiteral("-f"), QStringLiteral("image2"), QStringLiteral("-")},
                                         30000);
        const QImage img = QImage::fromData(out);
        if (!img.isNull()) {
            return img;
        }
    }
    return {};
}

QImage VideoThumbnails::frameFromCloud(const MediaRecord &row, int maxEdge)
{
    if (!m_proxy) {
        return {};
    }
    const QUrl url = m_proxy->urlFor(row.remotePath);
    return url.isValid() ? frameFromFile(url.toString(), maxEdge) : QImage();
}

bool VideoThumbnails::uploadSidecar(const MediaRecord &row, const QImage &frame)
{
    const auto dav = m_factory ? m_factory() : nullptr;
    if (!dav || frame.isNull()) {
        return false;
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    frame.save(&buffer, "JPEG", 85);
    const DavResult up = dav->put(sidecarPath(row.remotePath), bytes, std::nullopt, {}, true);
    return up.ok() || up.status == 412; // 412: somebody created it first
}

bool VideoThumbnails::createSidecar(const MediaRecord &row)
{
    return uploadSidecar(row, frameFromCloud(row));
}
