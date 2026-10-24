#pragma once

#include <QRect>
#include <QRectF>
#include <QString>
#include <functional>

#include "EditSaver.h"

struct VideoEdit {
    qint64 startMs = 0;
    qint64 endMs = 0; // 0 = until the end; beyond the end = clipped
    QRect crop;       // video pixels, empty = whole picture; clipped to the picture, rounded down to even numbers
    QRectF cropFraction; // alternative to `crop`: 0…1 of the picture (used when `crop` is empty)
};

struct VideoExportResult {
    bool ok = false;
    bool cancelled = false;
    QString path;  // the written file
    QString error; // readable reason
};

// Trim and crop through ffmpeg (re-encoded, so cuts are exact; the container stays the same). Like EditSaver: a temporary
// file next to the original, then an atomic replace (original times restored) or `<name>_edit[N].<ext>`. Failure and
// cancel leave the original untouched and remove every temporary file. `progress` gets 0…1 and returns false to cancel.
VideoExportResult exportVideo(const QString &input, const VideoEdit &edit, SaveMode mode, const std::function<bool(double)> &progress = {});
