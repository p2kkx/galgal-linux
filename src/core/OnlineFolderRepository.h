#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

#include "WebDavClient.h"

// Selected Nextcloud folders and their listing as rows of the media table (source 1, path "nextcloud:<remote path>").
class OnlineFolderRepository
{
public:
    static constexpr qint64 kRefreshIntervalMs = 10 * 60 * 1000;
    static constexpr int kMissingListingsToDelete = 2;

    struct RefreshResult {
        int added = 0, updated = 0, removed = 0;
        bool failed = false;    // server unreachable / error: nothing was changed
        bool throttled = false; // listed less than 10 minutes ago, no request made
        int status = 0;         // HTTP status of the failing request (0 = no answer, 401 = login rejected)
        QString error;
    };

    QStringList selected() const;
    // Only the selection; rows of dropped folders go away with the next refreshAll() that reaches the server.
    void setSelected(const QStringList &remoteFolders);

    // Folders (and everything below) whose pictures may be analysed on this device and downloaded for it.
    void setMlEnabled(const QString &remoteFolder, bool enabled);
    QStringList mlEnabledFolders() const;

    // Lists the folder recursively. A listing that fails anywhere changes nothing and counts as "not seen" for nobody.
    RefreshResult refresh(WebDavClient &dav, const QString &remoteFolder, bool force = false, qint64 nowMs = QDateTime::currentMSecsSinceEpoch());
    // All selected folders, then removes the cloud rows of folders that are no longer selected (only if the server answered).
    RefreshResult refreshAll(WebDavClient &dav, bool force = false, qint64 nowMs = QDateTime::currentMSecsSinceEpoch());

    static QString rowPrefix(const QString &remoteFolder); // "/Fotos" → "nextcloud:/Fotos", "/" → "nextcloud:"
};
