#include "KidsMode.h"
#include "GalleryController.h"

#include <QSqlDatabase>
#include <QStandardPaths>
#include <QtConcurrent>

#include "Database.h"
#include "MediaRepository.h"

GalleryController::GalleryController(QObject *parent)
    : QObject(parent)
    , m_trash(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/galgal-linux/thumbs"))
{
    connect(&m_trash, &TrashService::finished, this, [this](int ok, int failed) {
        Q_EMIT libraryChanged();
        Q_EMIT trashFinished(ok, failed);
    });
    connect(&m_trash, &TrashService::needsPermanentDeleteConfirmation, this, &GalleryController::permanentDeleteRequested);
    connect(&m_watcher, &LibraryWatcher::libraryChanged, this, &GalleryController::libraryChanged);
}

void GalleryController::configure(const ScanOptions &options)
{
    m_options = options;
    m_trash.setScanOptions(options);
    m_watcher.start(options);
    m_writeQueue.start(); // resumes rows left over from the last run
}

void GalleryController::rescan()
{
    if (m_scanning) {
        m_rescanQueued = true; // settings may have changed meanwhile; run again with the current options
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
        if (m_rescanQueued) {
            m_rescanQueued = false;
            rescan();
        }
    });
    watcher->setFuture(QtConcurrent::run([options] { return LibraryScanner().scan(options); }));
}

void GalleryController::setFavorite(const QList<qint64> &ids, bool favorite)
{
    if (KidsMode::active()) {
        return;
    }
    QSqlDatabase db = Database::connection();
    db.transaction();
    MediaRepository repo;
    for (qint64 id : ids) {
        repo.setFavorite(id, favorite);
    }
    db.commit();
    Q_EMIT libraryChanged();
}
