#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// image://viewer/<id>?o=<orientation>: full image, upright, optionally scaled down to the requested size.
class ViewerImageProvider : public QQuickAsyncImageProvider
{
public:
    ViewerImageProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool;
};
