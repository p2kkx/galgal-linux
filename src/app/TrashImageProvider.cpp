#include "TrashImageProvider.h"

#include <QFile>
#include <QImageReader>
#include <QQuickImageResponse>
#include <QRunnable>
#include <QUrlQuery>

#include "TrashService.h"

namespace {

class Response : public QQuickImageResponse, public QRunnable
{
public:
    Response(QString thumb, QString full, bool wantFull)
        : m_thumb(std::move(thumb))
        , m_full(std::move(full))
        , m_wantFull(wantFull)
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

    void run() override
    {
        if (!m_full.isEmpty() && (m_wantFull || !QFile::exists(m_thumb))) {
            QImageReader reader(m_full);
            reader.setAutoTransform(true);
            const QSize size = reader.size();
            const int limit = m_wantFull ? 2000 : 400;
            if (size.isValid() && qMax(size.width(), size.height()) > limit) {
                reader.setScaledSize(size.scaled(limit, limit, Qt::KeepAspectRatio));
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
    bool m_wantFull;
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
    // looked up here (UI thread) because the database connection is per thread
    if (const auto rec = m_service->record(recordId)) {
        fullPath = TrashService::trashedFilePath(rec->trashUrl);
    }
    auto *response = new Response(m_service->thumbnailPath(recordId), fullPath, full);
    m_pool.start(response);
    return response;
}
