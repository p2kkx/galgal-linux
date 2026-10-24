#include "ViewerImageProvider.h"

#include <QImageReader>
#include <QQuickImageResponse>
#include <QRunnable>

#include "ImageTransform.h"
#include "MediaRepository.h"

namespace {

class Response : public QQuickImageResponse, public QRunnable
{
public:
    Response(CloudThumbnails *cloud, qint64 id, QSize size)
        : m_cloud(cloud)
        , m_id(id)
        , m_size(size)
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

    void run() override
    {
        if (const auto r = MediaRepository().get(m_id)) {
            QString path = r->path;
            if (r->source == 1) {
                const auto local = m_cloud ? m_cloud->fullFile(*r) : std::nullopt;
                if (!local) {
                    Q_EMIT finished();
                    return;
                }
                path = *local;
            }
            QImageReader reader(path);
            reader.setAutoTransform(false);
            const QSize full = reader.size();
            const bool swap = r->orientation >= 5; // requested size is in displayed orientation
            if (m_size.isValid() && full.isValid()) {
                const QSize target = swap ? m_size.transposed() : m_size;
                if (full.width() > target.width() || full.height() > target.height()) {
                    reader.setScaledSize(full.scaled(target, Qt::KeepAspectRatio));
                }
            }
            m_image = applyOrientation(reader.read(), r->orientation);
        }
        Q_EMIT finished();
    }

private:
    CloudThumbnails *m_cloud;
    qint64 m_id;
    QSize m_size;
    QImage m_image;
};

}

ViewerImageProvider::ViewerImageProvider()
{
    m_pool.setMaxThreadCount(2);
}

QQuickImageResponse *ViewerImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto *response = new Response(m_cloud, id.section(QLatin1Char('?'), 0, 0).toLongLong(), requestedSize);
    m_pool.start(response);
    return response;
}
