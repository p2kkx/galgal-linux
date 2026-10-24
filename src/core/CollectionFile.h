#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>

// Album file format 4.2 (`<name>.galgal.json`, "galgal-collection", version 1). Item paths are relative to the folder of the
// album file, "/"-separated, never local paths.
struct CollectionItem {
    QString path; // empty = null (local-only entry)
    QString name;
    qint64 size = 0;
    QString takenAt; // EXIF local time as written there, optional
    QString addedAt; // ISO 8601 UTC
    QString localOnlyDevice; // empty = null
    // Merge key: the path, otherwise device + name + size
    QString key() const;
};

struct CollectionRemoved {
    QString path;          // like CollectionItem::path; empty for local-only entries
    QString name, device;  // local-only entries (extension of the spec: path is null, these identify the entry)
    qint64 size = 0;
    QString removedAt;
    QString key() const;
};

struct Collection {
    QString id, name, createdAt, modifiedAt, modifiedBy;
    QList<CollectionItem> items;
    QList<CollectionRemoved> removed;
    bool deleted = false; // grave marker: {"id", "deleted": true, "deletedAt"}
    QString deletedAt;
};

// What a device knows about a picture, for matching album entries.
struct MediaCandidate {
    qint64 id = 0;
    QString name, takenAt, remotePath;
    qint64 size = 0;
    int source = 0; // 0 local, 1 only cloud, 2 local + cloud
};

struct MediaIndexView {
    virtual ~MediaIndexView() = default;
    virtual QList<MediaCandidate> byRemotePath(const QString &remotePath) const = 0;
    virtual QList<MediaCandidate> byNameSize(const QString &name, qint64 size) const = 0;
};

namespace CollectionFile {
QByteArray toJson(const Collection &collection);
// Unknown fields are ignored; another format or a newer version, a missing id or broken JSON give nullopt and an error.
std::optional<Collection> fromJson(const QByteArray &json, QString *error);

// "<sanitised name>.galgal.json": / \ : * ? " < > | and control characters become "_", edges trimmed (also dots), at most
// 120 characters (code points), empty → "Album".
QString fileName(const QString &albumName);
// Both absolute paths from the user's root. relativePath("/galgal-collections", "/Fotos/a.jpg") = "../Fotos/a.jpg".
QString relativePath(const QString &collectionsDir, const QString &remoteFile);
QString resolvePath(const QString &collectionsDir, const QString &relativePath);

enum class MatchKind { ByPath, ByLink, ByNameSize, ByNameSizeDate, Ambiguous, None };
struct Match {
    MatchKind kind = MatchKind::None;
    qint64 mediaId = 0; // 0 unless the match is unique
};
// Order from the spec: (1) the resolved path is the cloud path of a known row (ByLink if that row is local + cloud),
// (2) name + exact size (+ taken date to tell several apart) must be unique. Anything else is never guessed.
Match match(const CollectionItem &item, const QString &collectionsDir, const MediaIndexView &index, const QString &thisDevice);
// New relative path for an entry that was found again through name + size (the cloud path of that row); empty if there
// is nothing to correct.
QString healedPath(const CollectionItem &item, const Match &m, const QString &collectionsDir, const MediaIndexView &index);
}
