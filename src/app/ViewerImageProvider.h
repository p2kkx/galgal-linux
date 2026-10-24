#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include "CloudThumbnails.h"

// image://viewer/<id>?o=<orientation>: full image, upright, optionally scaled down to the requested size.
class ViewerImageProvider : public QQuickAsyncImageProvider
{
public:
    ViewerImageProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
    // Cloud rows (source 1): the full image is downloaded fresh for every request.
    void setCloud(CloudThumbnails *cloud) { m_cloud = cloud; }

private:
    QThreadPool m_pool;
    CloudThumbnails *m_cloud = nullptr;
};
