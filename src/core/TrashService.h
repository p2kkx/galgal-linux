#pragma once

#include <QDateTime>
#include <QObject>
#include <optional>

#include "LibraryScanner.h"
#include "MediaTypes.h"

struct TrashRecord {
    qint64 id = 0;
    QString originalPath;
    QString trashUrl;
    qint64 trashedAtMs = 0;
    MediaType type = MediaType::Photo;
    QString name;
};

// Moves library files to the freedesktop trash through KIO and keeps our own records of what we trashed.
// All operations are asynchronous; results arrive through the signals.
class TrashService : public QObject
{
    Q_OBJECT
public:
    // `thumbDir` is the thumbnail cache directory; copies for trashed files live in <thumbDir>/trash/.
    explicit TrashService(const QString &thumbDir, QObject *parent = nullptr);

    void setScanOptions(const ScanOptions &options) { m_options = options; }

    void trash(const QList<qint64> &mediaIds);
    void restore(const QList<qint64> &trashRecordIds);
    void deletePermanently(const QList<qint64> &trashRecordIds);
    // Deletes only what this app trashed, never the whole system trash.
    void emptyAll();
    // For files that cannot be trashed, after the user confirmed: removes them from disk and the index.
    void deleteFilesPermanently(const QList<qint64> &mediaIds);
    // Drops records whose trash entry vanished (emptied or restored in a file manager).
    void reconcile();

    QList<TrashRecord> records() const;
    std::optional<TrashRecord> record(qint64 id) const;
    QString thumbnailPath(qint64 trashRecordId) const;
    // Path of the trashed file in the home trash, empty when it cannot be derived.
    static QString trashedFilePath(const QString &trashUrl);

Q_SIGNALS:
    void finished(int ok, int failed);
    void needsPermanentDeleteConfirmation(QList<qint64> mediaIds);
    void reconciled();
    void recordsChanged();

private:
    struct Batch;
    void finish(const std::shared_ptr<Batch> &batch);
    // kio_trash reuses entry names, so a record only counts while the trash entry is still the file we trashed.
    enum class Match { Yes, No, Unknown };
    static Match verify(const TrashRecord &record);

    QString m_thumbDir;
    ScanOptions m_options;
};
