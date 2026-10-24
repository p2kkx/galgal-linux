#include "ThumbnailImageProvider.h"

#include <QQuickImageResponse>
#include <QRunnable>
#include <QThread>

#include "MediaRepository.h"

namespace {

class Response : public QQuickImageResponse, public QRunnable
{
public:
    Response(ThumbnailCache &cache, CloudThumbnails *cloud, qint64 id)
        : m_cache(cache)
        , m_cloud(cloud)
        , m_id(id)
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

    void run() override
    {
        if (const auto record = MediaRepository().get(m_id)) {
            if (record->source == 1) {
                m_image = m_cloud ? m_cloud->thumbnail(*record) : QImage();
            } else {
                m_image = m_cache.load(*record);
            }
        }
        Q_EMIT finished();
    }

private:
    ThumbnailCache &m_cache;
    CloudThumbnails *m_cloud;
    qint64 m_id;
    QImage m_image;
};

}

ThumbnailImageProvider::ThumbnailImageProvider(const QString &cacheDir)
    : m_cache(cacheDir)
{
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount() / 2));
}

QQuickImageResponse *ThumbnailImageProvider::requestImageResponse(const QString &id, const QSize &)
{
    auto *response = new Response(m_cache, m_cloud, id.section(QLatin1Char('?'), 0, 0).toLongLong());
    m_pool.start(response);
    return response;
}
