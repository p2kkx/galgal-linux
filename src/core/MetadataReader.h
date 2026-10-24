#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <optional>

struct ImageMetadata {
    std::optional<qint64> exifTakenMs;
    int width = 0, height = 0, orientation = 1;
    qint64 durationMs = 0;
    std::optional<double> lat, lon;
    QList<QPair<QString, QString>> allTags;
};

namespace MetadataReader {
// Never throws; unreadable or exotic files give default values.
ImageMetadata read(const QString &path);
ImageMetadata readVideo(const QString &path);
}
