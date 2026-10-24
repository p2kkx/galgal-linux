#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <atomic>

#include "DuplicateFinder.h"

class CloudThumbnails;

// QML bridge for "Find duplicates": hashes new pictures in the background, then lists the groups. Only reports;
// deleting goes through the normal delete dialogs of the gallery.
class DuplicatesController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(int progressDone READ progressDone NOTIFY progressChanged)
    Q_PROPERTY(int progressTotal READ progressTotal NOTIFY progressChanged)
    Q_PROPERTY(int groupCount READ groupCount NOTIFY groupsChanged)

public:
    explicit DuplicatesController(CloudThumbnails *cloud = nullptr, QObject *parent = nullptr);
    ~DuplicatesController() override;

    bool scanning() const { return m_scanning; }
    int progressDone() const { return m_done; }
    int progressTotal() const { return m_total; }
    int groupCount() const { return int(m_groups.size()); }

    Q_INVOKABLE void scan(const QStringList &excludedFolders);
    Q_INVOKABLE void cancel();
    // [{items: [{id, name, path, width, height, size, best, cloud}]}], the biggest group first
    Q_INVOKABLE QVariantList groups() const { return m_groups; }

Q_SIGNALS:
    void scanningChanged();
    void progressChanged();
    void groupsChanged();
    void scanFinished(bool cancelled);

private:
    struct Result {
        QVariantList groups;
        bool cancelled = false;
    };
    CloudThumbnails *m_cloud;
    QFutureWatcher<Result> m_watcher;
    std::atomic_bool m_cancel{false};
    QVariantList m_groups;
    bool m_scanning = false;
    int m_done = 0, m_total = 0;
};
