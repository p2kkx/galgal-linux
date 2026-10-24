#pragma once

#include <QObject>

#include "LibraryScanner.h"
#include "LibraryWatcher.h"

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
    Q_INVOKABLE void notifyChanged() { Q_EMIT libraryChanged(); }
    Q_INVOKABLE void setFavorite(const QList<qint64> &ids, bool favorite);

Q_SIGNALS:
    void scanningChanged();
    // The index changed: models should reload.
    void libraryChanged();

private:
    ScanOptions m_options;
    LibraryWatcher m_watcher;
    bool m_scanning = false;
};
