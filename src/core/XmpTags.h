#pragma once

#include <QList>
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
}
