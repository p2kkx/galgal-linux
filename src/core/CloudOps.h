#pragma once

#include <QString>
#include <functional>

#include "MediaRepository.h"
#include "WebDavClient.h"

// Actions on pictures that live (also) in Nextcloud. Every method is all-or-nothing from the user's point of view: a
// network error returns ok = false and leaves the server and the index as they were.
class CloudOps
{
public:
    enum class DeleteScope { LocalOnly, CloudOnly, Both };
    struct OpResult {
        bool ok = false;
        QString error;
        QString path; // uploadCopy: remote path of the copy; saveLocally: local file
    };

    // `trashLocal` moves a local file to the trash (the app passes a KIO based function; tests delete the file).
    CloudOps(WebDavClient &dav, MediaRepository &repo, std::function<bool(const QString &localPath)> trashLocal);

    // Cloud-only: download, lossless turn, upload with the original modification time and If-Match. Local + cloud: only
    // the local file is turned, the sync client carries the change to the server.
    OpResult rotate(const MediaRecord &row, bool clockwise);
    OpResult replaceFromFile(const MediaRecord &cloudRow, const QString &editedLocalFile); // the editor's "replace original"
    OpResult uploadCopy(const MediaRecord &cloudRow, const QString &editedLocalFile);       // `<name>_edit[N].<ext>` next to it
    OpResult remove(const MediaRecord &row, DeleteScope scope);
    OpResult saveLocally(const MediaRecord &cloudRow, const QString &targetDir);

private:
    OpResult fail(const DavResult &r, const QString &fallback) const;
    WebDavClient &m_dav;
    MediaRepository &m_repo;
    std::function<bool(const QString &)> m_trashLocal;
};
