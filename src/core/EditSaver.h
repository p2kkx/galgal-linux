#pragma once

#include <QImage>
#include <QString>

enum class SaveMode { ReplaceOriginal, SaveCopy };

struct SaveResult {
    enum Status { Ok, ReadOnly, Unsupported, Failed } status = Failed;
    QString path;  // the file that was written (Ok only)
    QString error; // readable reason (Failed only)
};

// Writes an edited (upright) image. Replace swaps the original atomically and keeps its times; copy creates
// `<name>_edit.<ext>` (`_edit2`, …). EXIF, XMP, IPTC and the ICC profile of the original are carried over with
// orientation 1 and the new dimensions. Formats without a write path (HEIC, AVIF, GIF, …) cannot be replaced and are
// saved as JPEG copies. Any failure leaves the original untouched and removes the temporary file.
SaveResult saveEdited(const QString &originalPath, const QImage &edited, SaveMode mode);
