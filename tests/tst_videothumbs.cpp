#include <KLocalizedString>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include "CloudOps.h"
#include "CloudThumbnails.h"
#include "CloudVideoProxy.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "VideoThumbnails.h"

class tst_VideoThumbs : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    QString video; // 2 s, 320x240
    QByteArray videoBytes;
    int counter = 0;

    static bool haveFfmpeg() { return QProcess::execute("sh", {"-c", "command -v ffmpeg >/dev/null"}) == 0; }
    static std::function<std::unique_ptr<WebDavClient>()> factory(const FakeNextcloud &nc)
    {
        return [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 5000); };
    }
    MediaRecord videoRow(const QString &remote)
    {
        MediaRecord r;
        r.path = "nextcloud:" + remote;
        r.name = remote.mid(remote.lastIndexOf('/') + 1);
        r.source = 1;
        r.remotePath = remote;
        r.remoteEtag = "e1";
        r.size = videoBytes.size();
        r.type = MediaType::Video;
        return r;
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("galgal-linux");
        if (!haveFfmpeg()) {
            QSKIP("ffmpeg is not installed");
        }
        video = work.filePath("clip.mp4");
        QCOMPARE(QProcess::execute("ffmpeg", {"-v", "quiet", "-y", "-f", "lavfi", "-i", "testsrc=duration=2:size=320x240:rate=10", "-pix_fmt", "yuv420p", video}), 0);
        QFile f(video);
        QVERIFY(f.open(QIODevice::ReadOnly));
        videoBytes = f.readAll();
    }
    void init() { QVERIFY(Database::open(work.filePath(QString("v%1.db").arg(++counter)))); }

    void localFrameHasRequestedSize()
    {
        const QImage big = VideoThumbnails::frameFromFile(video, 400);
        QCOMPARE(big.size(), QSize(320, 240)); // never enlarged beyond the video
        QImage small = VideoThumbnails::frameFromFile(video, 160);
        QCOMPARE(small.width(), 160);
        QCOMPARE(small.height(), 120);
    }
    void cloudFrameThroughProxy()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", videoBytes);
        CloudVideoProxy proxy(factory(nc));
        VideoThumbnails thumbs(&proxy, factory(nc));
        const QImage img = thumbs.frameFromCloud(videoRow("/V/clip.mp4"), 160);
        QVERIFY(!img.isNull());
        QCOMPARE(img.size(), QSize(160, 120));
        QVERIFY(nc.requestCount("GET") > 0);
    }
    void sidecarIsCreatedOnceAndThenRead()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", videoBytes);
        CloudVideoProxy proxy(factory(nc));
        VideoThumbnails videos(&proxy, factory(nc));
        CloudThumbnails first(work.filePath("c1"), work.filePath("p1"), factory(nc));
        first.setVideoThumbnails(&videos);
        const MediaRecord row = videoRow("/V/clip.mp4");
        const QImage a = first.thumbnail(row);
        QVERIFY(!a.isNull());
        QVERIFY(nc.exists("/V/.thumb_clip.mp4.jpg")); // created next to the video
        QVERIFY(!QImage::fromData(nc.file("/V/.thumb_clip.mp4.jpg")).isNull());
        // another cache (another computer): the sidecar is read, the video is not touched again
        nc.clearRequests();
        CloudThumbnails second(work.filePath("c2"), work.filePath("p2"), factory(nc));
        second.setVideoThumbnails(&videos);
        QVERIFY(!second.thumbnail(row).isNull());
        for (const auto &r : nc.requests()) {
            QVERIFY2(r.method != "PUT", "no second upload");
            QVERIFY2(!r.path.endsWith("clip.mp4"), "the video itself is not read");
        }
    }
    void noUploadWhenSwitchedOff()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", videoBytes);
        CloudVideoProxy proxy(factory(nc));
        VideoThumbnails videos(&proxy, factory(nc));
        CloudThumbnails cache(work.filePath("c3"), work.filePath("p3"), factory(nc));
        cache.setVideoThumbnails(&videos);
        cache.setCreateSidecars(false);
        QVERIFY(!cache.thumbnail(videoRow("/V/clip.mp4")).isNull()); // still shown
        QVERIFY(!nc.exists("/V/.thumb_clip.mp4.jpg"));
        QCOMPARE(nc.requestCount("PUT"), 0);
    }
    void brokenVideoGivesNullAndNoSidecar()
    {
        FakeNextcloud nc;
        nc.putFile("/V/bad.mp4", "this is not a video at all");
        CloudVideoProxy proxy(factory(nc));
        VideoThumbnails videos(&proxy, factory(nc));
        CloudThumbnails cache(work.filePath("c4"), work.filePath("p4"), factory(nc));
        cache.setVideoThumbnails(&videos);
        QVERIFY(cache.thumbnail(videoRow("/V/bad.mp4")).isNull());
        QVERIFY(!nc.exists("/V/.thumb_bad.mp4.jpg"));
        QVERIFY(VideoThumbnails::frameFromFile(work.filePath("missing.mp4"), 100).isNull());
    }
    void sidecarGoesWithTheVideo()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", videoBytes);
        nc.putFile("/V/.thumb_clip.mp4.jpg", "thumb");
        auto dav = WebDavClient(NextcloudAccount{nc.url(), "alice"}, "secret", 5000);
        MediaRepository repo;
        CloudOps ops(dav, repo, [](const QString &) { return true; });
        MediaRecord row = videoRow("/V/clip.mp4");
        row.folder = "nextcloud:/V";
        row.id = repo.upsert(row);
        QVERIFY(row.id > 0);
        repo.updateCloud(row.id, 1, "/V/clip.mp4", "e1", 0);
        QVERIFY(repo.get(row.id).has_value());
        const auto res = ops.remove(*repo.get(row.id), CloudOps::DeleteScope::Both);
        QVERIFY2(res.ok, qPrintable(res.error));
        QVERIFY(!nc.exists("/V/clip.mp4"));
        QVERIFY(!nc.exists("/V/.thumb_clip.mp4.jpg"));
    }
};

QTEST_GUILESS_MAIN(tst_VideoThumbs)
#include "tst_videothumbs.moc"
