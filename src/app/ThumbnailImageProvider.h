#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include "ThumbnailCache.h"

// image://thumb/<media id>: decodes on a private thread pool so the UI thread never blocks.
class ThumbnailImageProvider : public QQuickAsyncImageProvider
{
public:
    explicit ThumbnailImageProvider(const QString &cacheDir);

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    ThumbnailCache &cache() { return m_cache; }

private:
    ThumbnailCache m_cache;
    QThreadPool m_pool;
};
