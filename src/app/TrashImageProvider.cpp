#include "TrashImageProvider.h"

#include <QImageReader>
#include <QQuickImageResponse>
#include <QRunnable>
#include <QUrlQuery>

#include "TrashService.h"

namespace {

class Response : public QQuickImageResponse, public QRunnable
{
public:
    Response(QString thumb, QString full)
        : m_thumb(std::move(thumb))
        , m_full(std::move(full))
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

    void run() override
    {
        if (!m_full.isEmpty()) {
            QImageReader reader(m_full);
            reader.setAutoTransform(true);
            const QSize size = reader.size();
            if (size.isValid() && qMax(size.width(), size.height()) > 2000) {
                reader.setScaledSize(size.scaled(2000, 2000, Qt::KeepAspectRatio));
            }
            m_image = reader.read();
        }
        if (m_image.isNull()) {
            m_image = QImage(m_thumb);
        }
        Q_EMIT finished();
    }

private:
    QString m_thumb, m_full;
    QImage m_image;
};

}

TrashImageProvider::TrashImageProvider(TrashService *service)
    : m_service(service)
{
    m_pool.setMaxThreadCount(2);
}

QQuickImageResponse *TrashImageProvider::requestImageResponse(const QString &id, const QSize &)
{
    const qint64 recordId = id.section(QLatin1Char('?'), 0, 0).toLongLong();
    const bool full = id.contains(QLatin1String("full=1"));
    QString fullPath;
    if (full) {
        // looked up here (UI thread) because the database connection is per thread
        if (const auto rec = m_service->record(recordId)) {
            fullPath = TrashService::trashedFilePath(rec->trashUrl);
        }
    }
    auto *response = new Response(m_service->thumbnailPath(recordId), fullPath);
    m_pool.start(response);
    return response;
}
