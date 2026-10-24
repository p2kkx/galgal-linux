#include <KLocalizedString>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <fcntl.h>
#include <sys/stat.h>

#include "FileTimes.h"
#include "VideoExporter.h"

class tst_VideoExport : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    static QByteArray hash(const QString &p)
    {
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
    }
    // a fresh 4 s test video with sound in its own folder
    QString makeVideo(const QString &name = "clip.mp4")
    {
        const QString dir = work.filePath(QString("d%1").arg(++counter));
        QDir().mkpath(dir);
        const QString path = dir + "/" + name;
        const int rc = QProcess::execute("ffmpeg", {"-v", "quiet", "-y", "-f", "lavfi", "-i", "testsrc=duration=4:size=320x240:rate=10", "-f", "lavfi", "-i",
                                                    "sine=frequency=440:duration=4", "-pix_fmt", "yuv420p", "-shortest", path});
        Q_ASSERT(rc == 0);
        const timespec when{1577836800, 123456789}; // 2020-01-01
        FileTimes::restore(path, {when, when});
        return path;
    }
    static double durationOf(const QString &path)
    {
        QProcess p;
        p.start("ffprobe", {"-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", path});
        p.waitForFinished(10000);
        return p.readAllStandardOutput().trimmed().toDouble();
    }
    static QSize sizeOf(const QString &path)
    {
        QProcess p;
        p.start("ffprobe", {"-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height", "-of", "csv=s=x:p=0", path});
        p.waitForFinished(10000);
        const QStringList wh = QString::fromLatin1(p.readAllStandardOutput().trimmed()).split('x');
        return wh.size() == 2 ? QSize(wh[0].toInt(), wh[1].toInt()) : QSize();
    }
    static QStringList filesIn(const QString &path)
    {
        return QDir(QFileInfo(path).path()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("galgal-linux");
        if (QProcess::execute("sh", {"-c", "command -v ffmpeg >/dev/null && command -v ffprobe >/dev/null"}) != 0) {
            QSKIP("ffmpeg/ffprobe are not installed");
        }
    }

    void trimGivesTheRequestedDuration()
    {
        const QString v = makeVideo();
        VideoEdit e;
        e.startMs = 1000;
        e.endMs = 3000;
        const auto r = exportVideo(v, e, SaveMode::SaveCopy);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(qAbs(durationOf(r.path) - 2.0) < 0.3);
        QCOMPARE(sizeOf(r.path), QSize(320, 240));
        // open end: from 2.5 s to the end
        VideoEdit rest;
        rest.startMs = 2500;
        const auto r2 = exportVideo(v, rest, SaveMode::SaveCopy);
        QVERIFY2(r2.ok, qPrintable(r2.error));
        QVERIFY(qAbs(durationOf(r2.path) - 1.5) < 0.3);
    }
    void cropGivesTheRequestedSize()
    {
        const QString v = makeVideo();
        VideoEdit e;
        e.crop = QRect(11, 9, 101, 77); // odd numbers: the encoder needs even ones, they are rounded down
        const auto r = exportVideo(v, e, SaveMode::SaveCopy);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(sizeOf(r.path), QSize(100, 76));
        // a rectangle sticking out of the picture is clipped
        VideoEdit out;
        out.crop = QRect(200, 100, 500, 500);
        const auto r2 = exportVideo(v, out, SaveMode::SaveCopy);
        QVERIFY2(r2.ok, qPrintable(r2.error));
        QCOMPARE(sizeOf(r2.path), QSize(120, 140));
        // trim and crop together
        VideoEdit both;
        both.startMs = 500;
        both.endMs = 2500;
        both.crop = QRect(0, 0, 160, 120);
        const auto r3 = exportVideo(v, both, SaveMode::SaveCopy);
        QVERIFY2(r3.ok, qPrintable(r3.error));
        QCOMPARE(sizeOf(r3.path), QSize(160, 120));
        QVERIFY(qAbs(durationOf(r3.path) - 2.0) < 0.3);
    }
    void cropFractionIsResolvedAgainstTheVideoSize()
    {
        const QString v = makeVideo();
        VideoEdit e;
        e.cropFraction = QRectF(0.25, 0.25, 0.5, 0.5); // the editor works with fractions of the picture
        const auto r = exportVideo(v, e, SaveMode::SaveCopy);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(sizeOf(r.path), QSize(160, 120));
    }
    void cropOnAPortraitPhoneVideoUsesTheDisplayedPicture()
    {
        // stored 320×240 but flagged "rotate 90°": shown as 240×320
        const QString plain = makeVideo("plain.mp4");
        const QString rotated = QFileInfo(plain).absolutePath() + "/rotated.mp4";
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "quiet", "-y", "-display_rotation", "90", "-i", plain, "-c", "copy", rotated}), 0);
        VideoEdit e;
        e.cropFraction = QRectF(0, 0, 1.0, 0.5); // the whole width of what is shown, its upper half
        const auto r = exportVideo(rotated, e, SaveMode::SaveCopy);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(sizeOf(r.path), QSize(240, 160)); // not "invalid crop" and not the wrong region
        VideoEdit pixels;
        pixels.crop = QRect(0, 0, 240, 320); // pixel crops are in displayed coordinates as well
        QVERIFY(exportVideo(rotated, pixels, SaveMode::SaveCopy).ok);
    }
    void copyNamingAndOriginalUntouched()
    {
        const QString v = makeVideo();
        const QByteArray before = hash(v);
        VideoEdit e;
        e.endMs = 1000;
        const auto a = exportVideo(v, e, SaveMode::SaveCopy);
        const auto b = exportVideo(v, e, SaveMode::SaveCopy);
        QVERIFY(a.ok && b.ok);
        QCOMPARE(QFileInfo(a.path).fileName(), QString("clip_edit.mp4"));
        QCOMPARE(QFileInfo(b.path).fileName(), QString("clip_edit2.mp4"));
        QCOMPARE(hash(v), before);
        QCOMPARE(filesIn(v), (QStringList{"clip.mp4", "clip_edit.mp4", "clip_edit2.mp4"})); // no temp files
        // the copy is a new file
        QVERIFY(QFileInfo(a.path).lastModified().toSecsSinceEpoch() > 1600000000);
    }
    void replaceKeepsMtime()
    {
        const QString v = makeVideo();
        const auto before = *FileTimes::save(v);
        VideoEdit e;
        e.endMs = 2000;
        const auto r = exportVideo(v, e, SaveMode::ReplaceOriginal);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.path, v);
        QVERIFY(qAbs(durationOf(v) - 2.0) < 0.3);
        const auto after = *FileTimes::save(v);
        QCOMPARE(after.mtime.tv_sec, before.mtime.tv_sec);
        QCOMPARE(after.mtime.tv_nsec, before.mtime.tv_nsec);
        QCOMPARE(filesIn(v), QStringList{"clip.mp4"});
    }
    void cancelLeavesNothingBehind()
    {
        const QString v = makeVideo();
        const QByteArray before = hash(v);
        VideoEdit e;
        e.endMs = 3000;
        int calls = 0;
        const auto r = exportVideo(v, e, SaveMode::SaveCopy, [&](double) {
            ++calls;
            return false; // the user cancels at the first sign of progress
        });
        QVERIFY(!r.ok);
        QVERIFY(r.cancelled);
        QCOMPARE(filesIn(v), QStringList{"clip.mp4"});
        QCOMPARE(hash(v), before);
        const auto rr = exportVideo(v, e, SaveMode::ReplaceOriginal, [](double) { return false; });
        QVERIFY(rr.cancelled);
        QCOMPARE(hash(v), before);
        QCOMPARE(filesIn(v), QStringList{"clip.mp4"});
    }
    void invalidRangeIsRejectedAndLongEndIsClipped()
    {
        const QString v = makeVideo();
        VideoEdit bad;
        bad.startMs = 3000;
        bad.endMs = 2000;
        QVERIFY(!exportVideo(v, bad, SaveMode::SaveCopy).ok);
        VideoEdit beyond;
        beyond.startMs = 5000; // after the end
        QVERIFY(!exportVideo(v, beyond, SaveMode::SaveCopy).ok);
        VideoEdit negative;
        negative.startMs = -500;
        negative.endMs = 1000;
        const auto n = exportVideo(v, negative, SaveMode::SaveCopy);
        QVERIFY2(n.ok, qPrintable(n.error));
        QVERIFY(qAbs(durationOf(n.path) - 1.0) < 0.3);
        VideoEdit clipped;
        clipped.startMs = 3000;
        clipped.endMs = 99000;
        const auto c = exportVideo(v, clipped, SaveMode::SaveCopy);
        QVERIFY2(c.ok, qPrintable(c.error));
        QVERIFY(qAbs(durationOf(c.path) - 1.0) < 0.4);
        QCOMPARE(filesIn(v).filter("_edit").size(), 2); // the rejected ones left nothing
    }
    void brokenAndMissingInputFailCleanly()
    {
        const QString dir = work.filePath("broken");
        QDir().mkpath(dir);
        const QString bad = dir + "/bad.mp4";
        QFile f(bad);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("this is not a video");
        f.close();
        const auto r = exportVideo(bad, {}, SaveMode::SaveCopy);
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
        QCOMPARE(filesIn(bad), QStringList{"bad.mp4"});
        QVERIFY(!exportVideo(dir + "/missing.mp4", {}, SaveMode::SaveCopy).ok);
    }
    void readOnlyReplaceFailsAndMkvWorks()
    {
        const QString v = makeVideo();
        const QByteArray before = hash(v);
        QVERIFY(QFile::setPermissions(v, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        VideoEdit e;
        e.endMs = 1000;
        const auto r = exportVideo(v, e, SaveMode::ReplaceOriginal);
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
        QCOMPARE(hash(v), before);
        QCOMPARE(filesIn(v), QStringList{"clip.mp4"});
        // other containers: mkv and webm get fitting encoders
        for (const char *ext : {"mkv", "webm"}) {
            const QString m = work.filePath(QString("d%1/movie.%2").arg(counter).arg(ext));
            QCOMPARE(QProcess::execute("ffmpeg", {"-v", "quiet", "-y", "-i", v, "-t", "1", m}), 0);
            const auto res = exportVideo(m, e, SaveMode::SaveCopy);
            QVERIFY2(res.ok, qPrintable(QString("%1: %2").arg(ext, res.error)));
            QVERIFY(res.path.endsWith(QString("movie_edit.%1").arg(ext)));
        }
    }
};

QTEST_GUILESS_MAIN(tst_VideoExport)
#include "tst_videoexport.moc"
