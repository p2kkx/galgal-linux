#include "LibraryWatcher.h"

#include <KDirWatch>
#include <QDir>
#include <QFileInfo>
#include <QtConcurrent>

LibraryWatcher::LibraryWatcher(QObject *parent)
    : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(1500);
    connect(&m_debounce, &QTimer::timeout, this, &LibraryWatcher::flush);
}

void LibraryWatcher::start(const ScanOptions &options)
{
    delete m_watch;
    m_options = options;
    m_pending.clear();
    m_watch = new KDirWatch(this);
    connect(m_watch, &KDirWatch::dirty, this, [this](const QString &p) { touched(p, false); });
    connect(m_watch, &KDirWatch::created, this, [this](const QString &p) { touched(p, false); });
    connect(m_watch, &KDirWatch::deleted, this, [this](const QString &p) { touched(p, false); });
    for (const QString &root : options.roots) {
        if (QFileInfo(root).isDir()) {
            m_watch->addDir(root, KDirWatch::WatchSubDirs | KDirWatch::WatchFiles);
        }
    }
}

void LibraryWatcher::touched(const QString &path, bool)
{
    if (m_options.hideHidden && path.contains(QLatin1String("/."))) {
        return;
    }
    const QFileInfo fi(path);
    // A changed file or folder means its parent folder (and below) must be re-scanned.
    const QString folder = fi.isDir() ? path : fi.absolutePath();
    // never above or at a library root that vanished (unplugged drive): scanFolder would not accept it anyway
    bool belowRoot = false;
    for (const QString &root : std::as_const(m_options.roots)) {
        const QString r = QDir::cleanPath(root);
        belowRoot = belowRoot || QDir::cleanPath(folder) == r || QDir::cleanPath(folder).startsWith(r + QLatin1Char('/'));
    }
    if (!belowRoot) {
        return;
    }
    m_pending.insert(folder);
    m_debounce.start();
}

void LibraryWatcher::flush()
{
    if (m_scanning) {
        m_debounce.start();
        return;
    }
    const QStringList folders(m_pending.cbegin(), m_pending.cend());
    m_pending.clear();
    if (folders.isEmpty()) {
        return;
    }
    m_scanning = true;
    const ScanOptions options = m_options;
    auto *watcher = new QFutureWatcher<int>(this);
    connect(watcher, &QFutureWatcher<int>::finished, this, [this, watcher] {
        const bool changed = watcher->result() > 0;
        watcher->deleteLater();
        m_scanning = false;
        if (changed) {
            Q_EMIT libraryChanged();
        }
    });
    watcher->setFuture(QtConcurrent::run([folders, options] {
        LibraryScanner scanner;
        int changes = 0;
        for (const QString &f : folders) {
            const ScanResult r = scanner.scanFolder(f, options);
            changes += r.added + r.updated + r.removed;
        }
        return changes;
    }));
}
