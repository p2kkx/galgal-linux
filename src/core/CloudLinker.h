#pragma once

#include <QList>
#include <QString>

#include "MediaRepository.h"
#include "NextcloudClientConfig.h"

// Keeps one row per picture that the Nextcloud desktop client syncs: a local file in a sync folder is "local + cloud"
// (source 2). Cloud-only rows for the same file are merged into it (favourite, tags, people move over).
class CloudLinker
{
public:
    explicit CloudLinker(const QList<SyncFolder> &folders)
        : m_folders(folders)
    {
    }

    bool active() const { return !m_folders.isEmpty(); }
    QString remoteFor(const QString &localPath) const { return NextcloudClientConfig::remoteFor(m_folders, localPath); }
    // Marks the local row as local + cloud (no-op outside the sync folders).
    void link(qint64 mediaId, const QString &localPath) const;
    // The same for a known remote path (backup pairs): merges a cloud-only row of it into the local row.
    static void linkTo(qint64 mediaId, const QString &remote);
    // The local files of these rows are gone. Rows that were local + cloud turn into cloud-only rows (same id, so
    // favourites and tags stay); returns the rows that really have to be deleted.
    QList<MediaRecord> unlink(const QList<MediaRecord> &goneRows) const;

private:
    QList<SyncFolder> m_folders;
};
