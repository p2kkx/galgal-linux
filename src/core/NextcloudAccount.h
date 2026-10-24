#pragma once

#include <QMetaType>
#include <QString>
#include <QUrl>

// One Nextcloud account. `server` has no trailing slash and may carry a sub path (https://host/nextcloud).
struct NextcloudAccount {
    QString server;
    QString loginName;

    bool isValid() const { return !server.isEmpty() && !loginName.isEmpty(); }
    // Key under which the app password lives in the credential store.
    QString credentialKey() const { return loginName + QLatin1Char('@') + server; }
    // …/remote.php/dav/files/<loginName>/<percent-encoded segments of remotePath>
    QUrl davUrl(const QString &remotePath = {}) const;
    // Inverse for hrefs of a multistatus answer (absolute URL or just a path): decoded, leading "/", no trailing "/".
    QString remoteFromDav(const QUrl &href) const;
};

Q_DECLARE_METATYPE(NextcloudAccount)
