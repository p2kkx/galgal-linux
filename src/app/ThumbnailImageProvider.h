#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include "CloudThumbnails.h"
#include "ThumbnailCache.h"

// image://thumb/<media id>: decodes on a private thread pool so the UI thread never blocks.
class ThumbnailImageProvider : public QQuickAsyncImageProvider
{
public:
    explicit ThumbnailImageProvider(const QString &cacheDir);

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    ThumbnailCache &cache() { return m_cache; }
    // Cloud rows (source 1) are served by this; without it they show the placeholder.
    void setCloud(CloudThumbnails *cloud) { m_cloud = cloud; }

private:
    ThumbnailCache m_cache;
    CloudThumbnails *m_cloud = nullptr;
    QThreadPool m_pool;
};
