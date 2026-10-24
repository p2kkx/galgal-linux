#pragma once

#include <QSet>
#include <QString>

#include "AlbumRepository.h"
#include "CollectionFile.h"
#include "WebDavClient.h"

// Two-way sync of the albums with the `*.galgal.json` files in the Nextcloud collections folder (spec 4.2): pull changed
// files (ETag), merge, write dirty albums with If-Match (412 → reload + merge, at most 5 rounds), rename = new file + remove the
// old one, delete = grave marker. Network problems leave every album dirty for the next run; entries that cannot be placed on
// this device are kept as "not available".
class CollectionSync
{
public:
    struct Result {
        int pulled = 0, pushed = 0, merged = 0, deleted = 0, conflicts412 = 0;
        bool offline = false, unauthorized = false;
        QString error;
    };

    CollectionSync(WebDavClient &dav, AlbumRepository &albums, const QString &collectionsDir, const QString &deviceName);

    Result syncAll();
    Result syncAlbum(qint64 albumId); // a full sync is cheap (ETags); the id only documents the caller's intent

private:
    struct RemoteFile {
        QString name, etag;
        Collection collection;
    };

    bool failed(const DavResult &r, Result &res) const;
    Collection toCollection(const Album &album) const;
    void applyToDb(qint64 albumId, const Collection &merged);
    void relinkUnmatched();
    void reconcile(const RemoteFile &remote, Result &res);
    void push(qint64 albumId, Result &res);
    QString uniqueFileName(const QString &desired);
    static bool sameContent(const Collection &a, const Collection &b);

    WebDavClient &m_dav;
    AlbumRepository &m_albums;
    QString m_dir, m_device;
    QSet<QString> m_existingNames; // file names in the collections folder, foreign ones included
};
