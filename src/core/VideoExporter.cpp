#include "VideoExporter.h"

#include <KLocalizedString>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <cerrno>
#include <cstdio>
#include <unistd.h>

#include "FileTimes.h"

namespace {

struct Probe {
    double durationSec = 0;
    QSize size;
};

bool probe(const QString &path, Probe *out)
{
    QProcess p;
    p.start(QStringLiteral("ffprobe"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-select_streams"), QStringLiteral("v:0"),
                                        QStringLiteral("-show_entries"), QStringLiteral("stream=width,height:stream_side_data=rotation:stream_tags=rotate:format=duration"), QStringLiteral("-of"),
                                        QStringLiteral("default=noprint_wrappers=1"), path});
    if (!p.waitForFinished(15000) || p.exitCode() != 0) {
        return false;
    }
    int w = 0, h = 0, rotation = 0;
    double d = 0;
    for (const QByteArray &line : p.readAllStandardOutput().split('\n')) {
        const QList<QByteArray> kv = line.trimmed().split('=');
        if (kv.size() != 2) {
            continue;
        }
        if (kv[0] == "width") {
            w = kv[1].toInt();
        } else if (kv[0] == "height") {
            h = kv[1].toInt();
        } else if (kv[0] == "duration") {
            d = kv[1].toDouble();
        } else if (kv[0] == "rotation" || kv[0] == "TAG:rotate") {
            rotation = qRound(kv[1].toDouble());
        }
    }
    if (w <= 0 || h <= 0 || d <= 0) {
        return false;
    }
    // ffmpeg turns the picture before the filters run: crop works on the displayed size, not the stored one
    if (qAbs(rotation) % 180 == 90) {
        std::swap(w, h);
    }
    *out = {d, QSize(w, h)};
    return true;
}

// Encoders that fit the container; mp4-like containers and mkv take H.264 + AAC, webm VP9 + Opus
QStringList codecArgsFor(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QLatin1String("webm")) {
        return {QStringLiteral("-c:v"), QStringLiteral("libvpx-vp9"), QStringLiteral("-crf"), QStringLiteral("32"), QStringLiteral("-b:v"), QStringLiteral("0"),
                QStringLiteral("-c:a"), QStringLiteral("libopus")};
    }
    QStringList args{QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"), QStringLiteral("veryfast"), QStringLiteral("-crf"),
                     QStringLiteral("20"), QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), QStringLiteral("-c:a"), QStringLiteral("aac")};
    if (s == QLatin1String("mp4") || s == QLatin1String("m4v") || s == QLatin1String("mov") || s == QLatin1String("3gp")) {
        args << QStringLiteral("-movflags") << QStringLiteral("+faststart");
    }
    return args;
}

}

VideoExportResult exportVideo(const QString &input, const VideoEdit &edit, SaveMode mode, const std::function<bool(double)> &progress)
{
    VideoExportResult result;
    const QFileInfo info(input);
    if (!info.exists()) {
        result.error = i18n("The video does not exist.");
        return result;
    }
    Probe pr;
    if (!probe(input, &pr)) {
        result.error = i18n("This file is not a video that can be edited.");
        return result;
    }
    if (mode == SaveMode::ReplaceOriginal && !info.isWritable()) {
        result.error = i18n("The file is write-protected. Save a copy instead.");
        return result;
    }
    const qint64 durationMs = qint64(pr.durationSec * 1000);
    const qint64 start = qMax<qint64>(0, edit.startMs);
    const qint64 end = edit.endMs <= 0 ? durationMs : qMin(edit.endMs, durationMs);
    if (start >= end) {
        result.error = i18n("The selected range is empty.");
        return result;
    }
    // crop: clip to the picture, then even numbers (the encoder needs them)
    QRect wanted = edit.crop;
    if (wanted.isNull() && !edit.cropFraction.isNull()) {
        wanted = QRect(qRound(edit.cropFraction.x() * pr.size.width()), qRound(edit.cropFraction.y() * pr.size.height()),
                       qRound(edit.cropFraction.width() * pr.size.width()), qRound(edit.cropFraction.height() * pr.size.height()));
    }
    QRect crop = wanted.isNull() ? QRect() : wanted.intersected(QRect(QPoint(0, 0), pr.size));
    if (!crop.isNull()) {
        crop = QRect(crop.x() & ~1, crop.y() & ~1, crop.width() & ~1, crop.height() & ~1);
        if (crop.width() < 2 || crop.height() < 2) {
            result.error = i18n("The selected area is too small.");
            return result;
        }
        if (crop == QRect(QPoint(0, 0), pr.size)) {
            crop = QRect();
        }
    }

    const QString dir = info.absolutePath();
    const QString suffix = info.suffix();
    const QString tmp = dir + QStringLiteral("/.") + info.completeBaseName() + QStringLiteral(".galgal-tmp.") + suffix;
    QFile::remove(tmp);
    QStringList args{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin"), QStringLiteral("-y"), QStringLiteral("-ss"),
                     QString::number(start / 1000.0, 'f', 3), QStringLiteral("-i"), input, QStringLiteral("-t"), QString::number((end - start) / 1000.0, 'f', 3)};
    if (!crop.isNull()) {
        args << QStringLiteral("-vf") << QStringLiteral("crop=%1:%2:%3:%4").arg(crop.width()).arg(crop.height()).arg(crop.x()).arg(crop.y());
    }
    args << codecArgsFor(suffix) << QStringLiteral("-map_metadata") << QStringLiteral("0") << QStringLiteral("-progress") << QStringLiteral("pipe:1")
         << QStringLiteral("-nostats") << tmp;

    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(QStringLiteral("ffmpeg"), args);
    if (!p.waitForStarted(10000)) {
        result.error = i18n("ffmpeg could not be started.");
        return result;
    }
    bool cancelled = false;
    QByteArray pending;
    while (p.state() != QProcess::NotRunning) {
        p.waitForReadyRead(200);
        pending += p.readAllStandardOutput();
        int nl;
        while ((nl = pending.indexOf('\n')) >= 0) {
            const QByteArray line = pending.left(nl).trimmed();
            pending.remove(0, nl + 1);
            if (line.startsWith("out_time_us=") || line.startsWith("out_time_ms=")) {
                const double us = line.mid(line.indexOf('=') + 1).toDouble();
                if (progress && !progress(qBound(0.0, us / 1000.0 / double(end - start), 1.0)) && !cancelled) {
                    cancelled = true;
                    p.kill();
                }
            }
        }
    }
    p.waitForFinished(5000);
    const QByteArray errors = p.readAllStandardError();
    if (cancelled || (progress && p.exitStatus() != QProcess::NormalExit)) {
        QFile::remove(tmp);
        result.cancelled = true;
        result.error = i18n("The export was cancelled.");
        return result;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0 || !QFileInfo::exists(tmp) || QFileInfo(tmp).size() == 0) {
        QFile::remove(tmp);
        result.error = i18n("ffmpeg failed: %1", QString::fromUtf8(errors).trimmed().section(QLatin1Char('\n'), -1));
        return result;
    }

    if (mode == SaveMode::ReplaceOriginal) {
        const QString target = info.canonicalFilePath();
        const auto times = FileTimes::save(target);
        QFile::setPermissions(tmp, QFile::permissions(target));
        if (std::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(target).constData()) != 0) {
            const QString reason = QString::fromLocal8Bit(std::strerror(errno));
            QFile::remove(tmp);
            result.error = reason;
            return result;
        }
        if (times) {
            FileTimes::restore(target, *times);
        }
        result.ok = true;
        result.path = input;
        return result;
    }
    for (int n = 1; n < 10000; ++n) {
        const QString path = dir + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("_edit") + (n > 1 ? QString::number(n) : QString())
            + QLatin1Char('.') + suffix;
        if (QFileInfo::exists(path)) {
            continue;
        }
        // link() never replaces an existing file
        if (::link(QFile::encodeName(tmp).constData(), QFile::encodeName(path).constData()) == 0) {
            QFile::remove(tmp);
            result.ok = true;
            result.path = path;
            return result;
        }
        if (errno == EEXIST) {
            continue;
        }
        if (QFile::rename(tmp, path)) {
            result.ok = true;
            result.path = path;
            return result;
        }
        break;
    }
    QFile::remove(tmp);
    result.error = i18n("The copy could not be created.");
    return result;
}
