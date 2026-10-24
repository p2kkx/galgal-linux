#pragma once

#include <QObject>
#include <QSet>
#include <QTimer>

#include "LibraryScanner.h"

class KDirWatch;

// Watches the library roots and delta-scans changed folders after a quiet period.
class LibraryWatcher : public QObject
{
    Q_OBJECT
public:
    explicit LibraryWatcher(QObject *parent = nullptr);
    void start(const ScanOptions &options);

Q_SIGNALS:
    void libraryChanged();

private:
    void touched(const QString &path, bool isFolderEvent);
    void flush();

    ScanOptions m_options;
    KDirWatch *m_watch = nullptr;
    QTimer m_debounce;
    QSet<QString> m_pending;
    bool m_scanning = false;
};
