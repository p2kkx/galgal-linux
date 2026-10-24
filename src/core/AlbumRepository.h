#pragma once

#include <QList>
#include <QString>
#include <optional>

struct Album {
    qint64 id = 0;
    QString uuid, name, etag, remoteFile;
    qint64 createdMs = 0, modifiedMs = 0, deletedMs = 0;
    int itemCount = 0;
    qint64 coverMediaId = 0;
    bool deleted = false;
    bool dirty = false;
};

struct AlbumItemInfo {
    QString key;         // remote path for cloud pictures, "local:<device>:<name>|<size>" for local-only ones
    qint64 mediaId = 0;  // 0 = not available here (picture unknown, moved or only on another device)
    QString name, relPath, takenAt, localOnlyDevice;
    qint64 size = 0, addedMs = 0;
    bool available() const { return mediaId > 0; }
};

struct AlbumRemovedInfo {
    QString key;
    qint64 removedMs = 0;
};

// Albums and their entries in the database. Pictures are only linked, never copied. Entries whose picture is gone stay
// (as "not available"); removing and deleting leaves tombstones so the sync can tell other devices.
class AlbumRepository
{
public:
    static QString defaultDevice(); // "galgal-linux@<host name>"
    explicit AlbumRepository(const QString &device = defaultDevice())
        : m_device(device)
    {
    }

    qint64 create(const QString &name); // 0 for an empty name
    void rename(qint64 albumId, const QString &name);
    void addMedia(qint64 albumId, const QList<qint64> &mediaIds);
    void removeMedia(qint64 albumId, const QList<qint64> &mediaIds);
    // Hides the album and keeps a grave marker for the sync; returns the member pictures (for "delete with files").
    QList<qint64> deleteAlbum(qint64 albumId);

    QList<Album> albums() const; // not deleted, sorted by name ignoring case
    std::optional<Album> get(qint64 albumId) const; // also deleted ones
    std::optional<Album> findByUuid(const QString &uuid) const;
    QList<qint64> albumsOf(qint64 mediaId) const;
    QList<qint64> mediaIds(qint64 albumId) const; // available pictures in the order they were added
    QList<AlbumItemInfo> items(qint64 albumId) const;
    void setItemMedia(qint64 albumId, const QString &key, qint64 mediaId);

    qint64 lastUsedAlbum() const; // 0 if none or deleted
    void setLastUsedAlbum(qint64 albumId);

    // Sync bookkeeping
    QList<qint64> dirtyAlbums() const;
    void markClean(qint64 albumId, const QString &etag, const QString &remoteFile);
    void setDirty(qint64 albumId, bool dirty);
    void setRemote(qint64 albumId, const QString &etag, const QString &remoteFile); // keeps the dirty flag
    QList<Album> allIncludingDeleted() const;
    QList<AlbumRemovedInfo> removedOf(qint64 albumId) const;
    // A clean album that was read from a remote album file.
    qint64 createRemote(const QString &uuid, const QString &name, qint64 createdMs, qint64 modifiedMs);
    // Replaces name, entries and tombstones (the state after a merge); the dirty flag is not touched.
    void replaceContents(qint64 albumId, const QString &name, qint64 modifiedMs, const QList<AlbumItemInfo> &items, const QList<AlbumRemovedInfo> &removed);
    void setDeleted(qint64 albumId, qint64 deletedMs); // grave: entries and tombstones go
    void purge(qint64 albumId);                         // forget the grave

private:
    QString m_device;
};
