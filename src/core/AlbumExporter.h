#pragma once

#include <QString>
#include <functional>

#include "AlbumRepository.h"
#include "CloudThumbnails.h"

// Export of an album as a folder (subfolder named after the album) or as a ZIP file (method "stored", no compression).
// Cloud pictures are downloaded temporarily; entries that are not available here are skipped; one failing picture does not
// stop the rest. A cancelled ZIP leaves no file behind.
class AlbumExporter
{
public:
    // done / total pictures so far; return false to cancel
    using Progress = std::function<bool(int done, int total)>;
    struct Result {
        int exported = 0, skipped = 0, failed = 0;
        bool cancelled = false;
        QString path; // the folder or ZIP file
        QString error;
    };

    // `cloud` may be null (no account): cloud pictures then count as failed.
    AlbumExporter(AlbumRepository &albums, CloudThumbnails *cloud);

    Result toFolder(qint64 albumId, const QString &targetDir, const Progress &progress);
    Result toZip(qint64 albumId, const QString &zipPath, const Progress &progress);

private:
    AlbumRepository &m_albums;
    CloudThumbnails *m_cloud;
};
