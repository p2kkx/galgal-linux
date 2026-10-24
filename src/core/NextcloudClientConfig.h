#pragma once

#include <QList>
#include <QString>

// One folder pair of the Nextcloud desktop client: files below `localPath` are the cloud files below `remotePath`.
struct SyncFolder {
    QString localPath;  // no trailing slash
    QString remotePath; // from the user's root, no trailing slash ("/" for the root)
    QString server;     // no trailing slash
    QString loginName;
};

namespace NextcloudClientConfig {
QString defaultPath(); // ~/.config/Nextcloud/nextcloud.cfg
// Empty if the file is missing or not understood. Tests pass their own file, never the real one.
QList<SyncFolder> read(const QString &cfgPath = defaultPath());
// Only the folder pairs of the account galgal is connected to (same server ignoring a trailing slash and the case of the
// host, same login); a pair of another account would map local files onto somebody else's cloud paths.
QList<SyncFolder> forAccount(const QList<SyncFolder> &folders, const QString &server, const QString &loginName);
// Cloud path of a local file inside one of the sync folders (the most specific folder wins), else empty.
QString remoteFor(const QList<SyncFolder> &folders, const QString &localPath);
}
