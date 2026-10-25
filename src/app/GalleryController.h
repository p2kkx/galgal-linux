#pragma once

#include "KidsMode.h"

#include <QObject>

#include "LibraryScanner.h"
#include "LibraryWatcher.h"
#include "TrashService.h"
#include "WriteQueue.h"

// Scan orchestration and library-wide actions; selection lives in MediaGridModel.
class GalleryController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)

public:
    explicit GalleryController(QObject *parent = nullptr);

    bool scanning() const { return m_scanning; }
    // Sets the folders to index and (re)starts the file watcher.
    void configure(const ScanOptions &options);

    Q_INVOKABLE void rescan();
    TrashService *trashService() { return &m_trash; }
    WriteQueue *writeQueue() { return &m_writeQueue; }
    Q_INVOKABLE void trash(const QList<qint64> &mediaIds) { if (!KidsMode::active()) m_trash.trash(mediaIds); }
    Q_INVOKABLE void deleteFilesPermanently(const QList<qint64> &mediaIds) { if (!KidsMode::active()) m_trash.deleteFilesPermanently(mediaIds); }
    Q_INVOKABLE void restoreFromTrash(const QList<qint64> &recordIds) { if (!KidsMode::active()) m_trash.restore(recordIds); }
    Q_INVOKABLE void deleteFromTrash(const QList<qint64> &recordIds) { if (!KidsMode::active()) m_trash.deletePermanently(recordIds); }
    Q_INVOKABLE void emptyTrash() { if (!KidsMode::active()) m_trash.emptyAll(); }
    Q_INVOKABLE void reconcileTrash() { m_trash.reconcile(); }
    Q_INVOKABLE void notifyChanged() { Q_EMIT libraryChanged(); }
    Q_INVOKABLE void setFavorite(const QList<qint64> &ids, bool favorite);

Q_SIGNALS:
    void scanningChanged();
    // The index changed: models should reload.
    void libraryChanged();
    // These files cannot be moved to the trash; the UI must ask before deleting them for good.
    void permanentDeleteRequested(const QList<qint64> &mediaIds);
    void trashFinished(int ok, int failed);

private:
    ScanOptions m_options;
    LibraryWatcher m_watcher;
    TrashService m_trash;
    WriteQueue m_writeQueue;
    bool m_scanning = false;
    bool m_rescanQueued = false;
};
