#pragma once

#include <QStringList>

enum class MediaType { Photo = 0, Video = 1 };

enum class SortMode { Smart = 0, ExifTaken = 1, FileCreated = 2, FileModified = 3, Name = 4 };

namespace MediaExtensions {
using namespace Qt::StringLiterals;
inline const QStringList photos{u"jpg"_s, u"jpeg"_s, u"png"_s, u"gif"_s, u"webp"_s, u"heic"_s, u"heif"_s, u"avif"_s, u"tif"_s, u"tiff"_s};
inline const QStringList videos{u"mp4"_s, u"mov"_s, u"m4v"_s, u"mkv"_s, u"webm"_s, u"3gp"_s};
}
