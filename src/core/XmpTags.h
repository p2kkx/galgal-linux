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
};

enum class XmpWriteResult { Ok, ReadOnly, Unsupported, Failed };

namespace XmpTags {
// JPEG, PNG, WebP, TIFF. Everything else keeps its tags in the database only (no sidecar files).
bool supportsWriting(const QString &path);
// Never throws; unreadable files give empty data.
XmpTagData read(const QString &path);
// dc:subject plus galgal:Tags entries without Confidence, deduplicated case-insensitively.
QStringList manualTags(const XmpTagData &data);
// Read-modify-write: replaces dc:subject and the confidence-less galgal:Tags entries, keeps everything else
// (other XMP, EXIF, AUTO tags) and the file's access/modification times. Never throws.
// Number of read() calls so far (lets tests assert that unchanged files are not re-read).
int readCount();
XmpWriteResult writeManual(const QString &path, const QStringList &manual, const QString &appVersion);
}
