#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

class TrashService;

// image://trash/<record id>[?full=1]: thumbnail copy of a trashed file, or the file itself for ?full=1.
class TrashImageProvider : public QQuickAsyncImageProvider
{
public:
    explicit TrashImageProvider(TrashService *service);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    TrashService *m_service;
    QThreadPool m_pool;
};
