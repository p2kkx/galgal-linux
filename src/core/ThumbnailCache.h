#pragma once

#include <QImage>
#include <QString>

#include "MediaRepository.h"

// On-disk JPEG thumbnails keyed by sha1(path + mtime + size + orientation).
// Failures leave a "<key>.fail" marker so broken files are not decoded again until their key changes.
class ThumbnailCache
{
public:
    explicit ThumbnailCache(const QString &dir);

    QString cachedPath(const MediaRecord &record) const;
    QImage load(const MediaRecord &record, int maxEdge = 400);
    void invalidate(const MediaRecord &record);

    // Number of real decode attempts so far (test hook).
    static int decodeCount();

private:
    QString basePath(const MediaRecord &record) const;
    QImage decodePhoto(const QString &path, int orientation, int maxEdge) const;
    QImage decodeVideo(const QString &path, int maxEdge) const;
    static QImage placeholder(int maxEdge);

    QString m_dir;
};
