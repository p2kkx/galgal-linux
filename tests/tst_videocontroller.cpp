#include <KLocalizedString>
#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "MemoryCredentialStore.h"
#include "NextcloudController.h"
#include "VideoController.h"

class tst_VideoController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    static qint64 row(const QString &path, MediaType type, int source = 0, const QString &remote = {})
    {
        MediaRecord r;
        r.path = path;
        r.folder = QFileInfo(path).path();
        r.name = QFileInfo(path).fileName();
        r.type = type;
        const qint64 id = MediaRepository().upsert(r);
        if (source != 0) {
            MediaRepository().updateCloud(id, source, remote, "e", 0);
        }
        return id;
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("vc%1.db").arg(++counter)))); }

    void clampSeekStaysInsideTheVideo()
    {
        QCOMPARE(VideoController::clampSeek(10000, 5000, 60000), qint64(15000));
        QCOMPARE(VideoController::clampSeek(10000, -5000, 60000), qint64(5000));
        QCOMPARE(VideoController::clampSeek(2000, -5000, 60000), qint64(0));
        QCOMPARE(VideoController::clampSeek(58000, 5000, 60000), qint64(60000));
        QCOMPARE(VideoController::clampSeek(0, 5000, 0), qint64(0)); // unknown duration: stays at the start
        QCOMPARE(VideoController::kSeekStepMs, 5000);
    }
    void localAndCloudSources()
    {
        FakeNextcloud nc;
        nc.putFile("/V/c.mp4", "bytes");
        NextcloudController nextcloud(std::make_unique<MemoryCredentialStore>(), work.filePath("cache"), work.filePath("data"));
        nextcloud.setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        VideoController c(&nextcloud);
        const qint64 local = row("/home/u/clips/a b.mp4", MediaType::Video);
        const qint64 cloud = row("nextcloud:/V/c.mp4", MediaType::Video, 1, "/V/c.mp4");
        const QUrl l = c.sourceFor(local);
        QVERIFY(l.isLocalFile());
        QCOMPARE(l.toLocalFile(), QString("/home/u/clips/a b.mp4"));
        const QUrl u = c.sourceFor(cloud);
        QCOMPARE(u.scheme(), QString("http"));
        QCOMPARE(u.host(), QString("127.0.0.1"));
        QVERIFY(u.path().endsWith("/c.mp4"));
        QVERIFY(!u.toString().contains("secret"));
        // a local + cloud picture plays from the local file
        const qint64 both = row("/home/u/Nextcloud/b.mp4", MediaType::Video, 2, "/V/b.mp4");
        QVERIFY(c.sourceFor(both).isLocalFile());
        QVERIFY(!c.sourceFor(424242).isValid() || c.sourceFor(424242).isEmpty());
    }
    void cloudSourceNeedsAnAccount()
    {
        NextcloudController nextcloud(std::make_unique<MemoryCredentialStore>(), work.filePath("cache"), work.filePath("data"));
        VideoController c(&nextcloud);
        QSignalSpy message(&c, &VideoController::message);
        const qint64 cloud = row("nextcloud:/V/c.mp4", MediaType::Video, 1, "/V/c.mp4");
        QVERIFY(c.sourceFor(cloud).isEmpty());
        QCOMPARE(message.size(), 1);
        QVERIFY(!message[0][0].toString().isEmpty());
        VideoController without(nullptr);
        QVERIFY(without.sourceFor(cloud).isEmpty());
    }
    void exportRunsInBackgroundAndAnnouncesTheNewFile()
    {
        if (QProcess::execute("sh", {"-c", "command -v ffmpeg >/dev/null"}) != 0) {
            QSKIP("ffmpeg is not installed");
        }
        const QString dir = work.filePath("lib");
        QDir().mkpath(dir);
        const QString path = dir + "/clip.mp4";
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "quiet", "-y", "-f", "lavfi", "-i", "testsrc=duration=3:size=320x240:rate=10", "-pix_fmt", "yuv420p", path}), 0);
        const qint64 id = row(path, MediaType::Video);
        VideoController c(nullptr);
        QSignalSpy done(&c, &VideoController::exportFinished);
        QSignalSpy progress(&c, &VideoController::exportProgress);
        QVERIFY(!c.exporting());
        c.startExport(id, 500, 2500, QRectF(0, 0, 0.5, 0.5), false);
        QVERIFY(c.exporting());
        c.startExport(id, 0, 1000, QRectF(), false); // a second export while one runs is refused
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 20000);
        QVERIFY(done[0][0].toBool() != done[1][0].toBool() || done[0][1] != done[1][1]);
        QVERIFY(!c.exporting());
        bool anyOk = false;
        for (const auto &d : done) {
            if (d[0].toBool()) {
                anyOk = true;
                QCOMPARE(d[1].toString(), dir + "/clip_edit.mp4");
                QVERIFY(QFile::exists(d[1].toString()));
            }
        }
        QVERIFY(anyOk);
        QVERIFY(progress.size() >= 1);
    }
    void cloudVideosAreRefused()
    {
        VideoController c(nullptr);
        QSignalSpy done(&c, &VideoController::exportFinished);
        const qint64 cloud = row("nextcloud:/V/c.mp4", MediaType::Video, 1, "/V/c.mp4");
        c.startExport(cloud, 0, 1000, QRectF(), false);
        QCOMPARE(done.size(), 1);
        QVERIFY(!done[0][0].toBool());
        QVERIFY(!done[0][1].toString().isEmpty());
        QVERIFY(!c.exporting());
        c.startExport(424242, 0, 1000, QRectF(), false);
        QCOMPARE(done.size(), 2);
        QVERIFY(!done[1][0].toBool());
    }
    void disconnectClosesTheProxy()
    {
        FakeNextcloud nc;
        nc.putFile("/V/c.mp4", "bytes");
        NextcloudController nextcloud(std::make_unique<MemoryCredentialStore>(), work.filePath("cache"), work.filePath("data"));
        nextcloud.setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        VideoController c(&nextcloud);
        const qint64 cloud = row("nextcloud:/V/c.mp4", MediaType::Video, 1, "/V/c.mp4");
        QVERIFY(c.sourceFor(cloud).isValid());
        QCOMPARE(nextcloud.videoProxy()->openPorts(), 1);
        nextcloud.disconnectAccount();
        QCOMPARE(nextcloud.videoProxy()->openPorts(), 0); // no open port for a forgotten account
    }
};

QTEST_GUILESS_MAIN(tst_VideoController)
#include "tst_videocontroller.moc"
