#include "DuplicatesController.h"

#include <QtConcurrent>

#include "CloudThumbnails.h"

DuplicatesController::DuplicatesController(CloudThumbnails *cloud, QObject *parent)
    : QObject(parent)
    , m_cloud(cloud)
{
    connect(&m_watcher, &QFutureWatcher<Result>::finished, this, [this] {
        const Result r = m_watcher.result();
        m_groups = r.groups;
        m_scanning = false;
        Q_EMIT scanningChanged();
        Q_EMIT groupsChanged();
        Q_EMIT scanFinished(r.cancelled);
    });
}

DuplicatesController::~DuplicatesController()
{
    m_cancel = true;
    m_watcher.waitForFinished();
}

void DuplicatesController::cancel()
{
    m_cancel = true;
}

void DuplicatesController::scan(const QStringList &excludedFolders)
{
    if (m_scanning) {
        return;
    }
    m_scanning = true;
    m_cancel = false;
    m_done = m_total = 0;
    Q_EMIT scanningChanged();
    Q_EMIT progressChanged();
    CloudThumbnails *cloud = m_cloud;
    m_watcher.setFuture(QtConcurrent::run([this, cloud, excludedFolders] {
        DuplicateFinder finder([cloud](const MediaRecord &r) -> std::optional<QImage> {
            if (r.source != 1) {
                return DuplicateFinder::loadUpright(r.path);
            }
            if (!cloud) {
                return std::nullopt;
            }
            const QImage preview = cloud->thumbnail(r, 128); // upright, small
            return preview.isNull() ? std::nullopt : std::optional<QImage>(preview);
        });
        finder.hashMissing(&m_cancel, [this](int done, int total) {
            QMetaObject::invokeMethod(
                this,
                [this, done, total] {
                    m_done = done;
                    m_total = total;
                    Q_EMIT progressChanged();
                },
                Qt::QueuedConnection);
        });
        Result result;
        result.cancelled = m_cancel.load();
        MediaRepository repo;
        for (const DuplicateGroup &g : finder.groups(excludedFolders)) {
            QVariantList items;
            for (const qint64 id : g.mediaIds) {
                const auto row = repo.get(id);
                if (!row) {
                    continue;
                }
                items.append(QVariantMap{{QStringLiteral("id"), id},
                                         {QStringLiteral("name"), row->name},
                                         {QStringLiteral("path"), row->path},
                                         {QStringLiteral("width"), row->width},
                                         {QStringLiteral("height"), row->height},
                                         {QStringLiteral("size"), row->size},
                                         {QStringLiteral("best"), id == g.bestId},
                                         {QStringLiteral("cloud"), row->source != 0}});
            }
            result.groups.append(QVariantMap{{QStringLiteral("items"), items}});
        }
        return result;
    }));
}
