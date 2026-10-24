#include "GalleryController.h"

#include <QSqlDatabase>
#include <QtConcurrent>

#include "Database.h"
#include "MediaRepository.h"

GalleryController::GalleryController(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &LibraryWatcher::libraryChanged, this, &GalleryController::libraryChanged);
}

void GalleryController::configure(const ScanOptions &options)
{
    m_options = options;
    m_watcher.start(options);
}

void GalleryController::rescan()
{
    if (m_scanning) {
        return;
    }
    m_scanning = true;
    Q_EMIT scanningChanged();
    const ScanOptions options = m_options;
    auto *watcher = new QFutureWatcher<ScanResult>(this);
    connect(watcher, &QFutureWatcher<ScanResult>::finished, this, [this, watcher] {
        const ScanResult r = watcher->result();
        watcher->deleteLater();
        m_scanning = false;
        Q_EMIT scanningChanged();
        if (r.added + r.updated + r.removed > 0) {
            Q_EMIT libraryChanged();
        }
    });
    watcher->setFuture(QtConcurrent::run([options] { return LibraryScanner().scan(options); }));
}

void GalleryController::setFavorite(const QList<qint64> &ids, bool favorite)
{
    QSqlDatabase db = Database::connection();
    db.transaction();
    MediaRepository repo;
    for (qint64 id : ids) {
        repo.setFavorite(id, favorite);
    }
    db.commit();
    Q_EMIT libraryChanged();
}
