#pragma once

#include <QImage>
#include <QString>
#include <functional>
#include <memory>

#include "CloudVideoProxy.h"
#include "MediaRepository.h"
#include "WebDavClient.h"

// Video frames for thumbnails through ffmpeg (a file or a URL), and the Nextcloud sidecar `.thumb_<video>.jpg` next to a
// cloud video: read by CloudThumbnails, created here from a frame streamed through the proxy.
class VideoThumbnails
{
public:
    VideoThumbnails(CloudVideoProxy *proxy, std::function<std::unique_ptr<WebDavClient>()> clientFactory);

    // The frame at 1 s (0 s for very short videos), long edge at most maxEdge, never enlarged. Null if ffmpeg is missing
    // or the file is no video. `source` may be a file path or an http URL. Waits with an event loop, so it is safe to call
    // from any thread that has one.
    static QImage frameFromFile(const QString &source, int maxEdge = 400);
    QImage frameFromCloud(const MediaRecord &videoRow, int maxEdge = 400);
    // Uploads `frame` as the sidecar unless one exists (If-None-Match); true also when it was there already.
    bool uploadSidecar(const MediaRecord &videoRow, const QImage &frame);
    bool createSidecar(const MediaRecord &videoRow);
    static QString sidecarPath(const QString &remoteVideoPath);

private:
    CloudVideoProxy *m_proxy;
    std::function<std::unique_ptr<WebDavClient>()> m_factory;
};
