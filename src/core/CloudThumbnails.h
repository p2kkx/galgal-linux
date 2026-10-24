#pragma once

#include <QImage>
#include <QString>
#include <functional>
#include <memory>
#include <optional>

#include "MediaRepository.h"
#include "WebDavClient.h"

// Thumbnails and full images of cloud rows (source 1). Thumbnails are cut from the downloaded file (400 px long edge,
// JPEG quality 75, EXIF rotation applied here) and cached by remote path + etag + size. Full images are always fetched
// fresh and never come from the thumbnail cache. Without a connection nothing is cached and the answers are empty.
class VideoThumbnails;

class CloudThumbnails
{
public:
    // `clientFactory` is called per request (worker threads) and may return nullptr if there is no account.
    CloudThumbnails(const QString &cacheDir, const QString &permanentDir, std::function<std::unique_ptr<WebDavClient>()> clientFactory);

    QImage thumbnail(const MediaRecord &cloudRow, int maxEdge = 400);
    // Local copy of the current server version (fresh download), or nullopt.
    std::optional<QString> fullFile(const MediaRecord &cloudRow);

    void clear();
    qint64 sizeBytes() const;
    // "Store thumbnails permanently": new thumbnails go to the data directory instead of the (clearable) cache directory.
    void setKeepPermanently(bool keep) { m_permanent = keep; }
    // Videos without a sidecar get a frame streamed through the proxy; with `create` it is also uploaded as the sidecar.
    void setVideoThumbnails(VideoThumbnails *videos) { m_videos = videos; }
    void setCreateSidecars(bool create) { m_createSidecars = create; }

private:
    QString thumbPath(const QString &baseDir, const MediaRecord &row, int maxEdge) const;
    QImage fromBytes(const QByteArray &data, const QString &name, int maxEdge) const;

    QString m_cacheDir, m_permanentDir;
    std::function<std::unique_ptr<WebDavClient>()> m_factory;
    bool m_permanent = false;
    VideoThumbnails *m_videos = nullptr;
    bool m_createSidecars = true;
};
