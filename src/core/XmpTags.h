#pragma once

#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <optional>

struct XmpGalgalTag {
    QString label;
    std::optional<double> confidence; // none = set by hand (MANUAL), otherwise AUTO
    QString appVersion;
};

struct XmpTagData {
    QStringList subjects;            // dc:subject
    QList<XmpGalgalTag> galgalTags;  // galgal:Tags (format of the phone app)
    QStringList faceNames;           // mwg-rs:RegionList entries of Type=Face (read only)
    bool ok = true;                  // false: the file could not be read (not the same as "has no tags")
};

struct FaceRegion {
    QString name;
    QRectF box; // fractions of the upright picture (x, y = top left)
};

enum class XmpWriteResult { Ok, ReadOnly, Unsupported, Failed };

namespace XmpTags {
// JPEG, PNG, WebP, TIFF. Everything else keeps its tags in the database only (no sidecar files).
bool supportsWriting(const QString &path);
// Never throws; unreadable files give empty data.
XmpTagData read(const QString &path);
// dc:subject plus galgal:Tags entries without Confidence, deduplicated case-insensitively.
QStringList manualTags(const XmpTagData &data);
// Number of read() calls so far (lets tests assert that unchanged files are not re-read).
int readCount();
// Read-modify-write on a copy that replaces the file atomically (a crash or a full disk leaves the original intact,
// so the folder must be writable): replaces dc:subject and the confidence-less galgal:Tags entries, keeps everything
// else (other XMP, EXIF) and the file's access/modification times. AUTO tags (with confidence) stay, or, if
// `keepAuto` is given, only those whose label is listed there (the user removed the others). Never throws.
XmpWriteResult writeManual(const QString &path, const QStringList &manual, const QString &appVersion,
                           const std::optional<QStringList> &keepAuto = std::nullopt);
// Replaces exactly the galgal:Tags entries that carry a confidence (the AUTO tags) with `autos` (entries without
// confidence are ignored); manual tags and all other XMP stay. Same atomic copy-and-rename as writeManual.
XmpWriteResult writeAuto(const QString &path, const QList<XmpGalgalTag> &autos, const QString &appVersion);
// Adds the named faces as MWG regions (Type=Face). Existing regions are never removed: a face whose position matches a
// Face region that is already there (centre within 5 % of the picture) renames that region, the others are appended.
XmpWriteResult writeFaceNames(const QString &path, const QList<FaceRegion> &faces);
}
