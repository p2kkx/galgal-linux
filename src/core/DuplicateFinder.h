#pragma once

#include <QImage>
#include <QList>
#include <QStringList>
#include <atomic>
#include <functional>
#include <optional>

#include "MediaRepository.h"

struct DuplicateGroup {
    QList<qint64> mediaIds;
    qint64 bestId = 0; // highest resolution, then largest file
};

// Finds pictures that look the same: 64-bit dHash, at most 5 bits apart, same aspect ratio. Only reports; never deletes.
class DuplicateFinder
{
public:
    static constexpr int kMaxBits = 5;
    // Gives the upright picture of a row (Cloud rows: a small preview); nullopt = cannot be read (not retried until the file changes).
    using ImageProvider = std::function<std::optional<QImage>(const MediaRecord &)>;
    explicit DuplicateFinder(ImageProvider imageFor = {});

    // Reads the file with its EXIF orientation applied, at most 256 px on the long side; nullopt if unreadable or absurdly large.
    static std::optional<QImage> loadUpright(const QString &path);

    // Hashes photos that have no hash for their current content. Returns how many were hashed (flat or unreadable ones
    // are marked as done too). `progress(done, total)` after each picture; `cancel` stops between pictures.
    int hashMissing(std::atomic_bool *cancel, const std::function<void(int, int)> &progress);
    void storeHash(qint64 mediaId, std::optional<quint64> hash, qint64 stamp);
    // Groups of two or more, the biggest first. Hidden and excluded folders are skipped.
    QList<DuplicateGroup> groups(const QStringList &excludedFolders) const;

private:
    ImageProvider m_imageFor;
};
