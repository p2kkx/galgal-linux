#include <KLocalizedString>
#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>

#include "CloudThumbnails.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"

class tst_CloudThumbs : public QObject
{
    Q_OBJECT
    QTemporaryDir work;

    // JPEG bytes: w x h, optionally with an EXIF orientation
    QByteArray jpeg(int w, int h, int orientation = 1)
    {
        QImage img(w, h, QImage::Format_RGB32);
        img.fill(QColor(200, 50, 50));
        const QString p = work.filePath(QString("src%1.jpg").arg(qrand_counter++));
        Q_ASSERT(img.save(p, "JPEG", 90));
        if (orientation != 1) {
            auto image = Exiv2::ImageFactory::open(p.toStdString());
            image->readMetadata();
            image->exifData()["Exif.Image.Orientation"] = uint16_t(orientation);
            image->writeMetadata();
        }
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return f.readAll();
    }
    int qrand_counter = 0;

    static MediaRecord row(const FakeNextcloud &nc, const QString &remote, MediaType type = MediaType::Photo)
    {
        MediaRecord r;
        r.id = 1;
        r.path = "nextcloud:" + remote;
        r.name = QFileInfo(remote).fileName();
        r.source = 1;
        r.remotePath = remote;
        r.remoteEtag = nc.etagOf(remote);
        r.size = nc.file(remote).size();
        r.type = type;
        return r;
    }
    static std::function<std::unique_ptr<WebDavClient>()> factory(const FakeNextcloud &nc)
    {
        return [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); };
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void thumbnailIs400pxAndRotated()
    {
        FakeNextcloud nc;
        nc.putFile("/P/portrait.jpg", jpeg(800, 400, 6)); // stored landscape, displayed portrait
        nc.putFile("/P/land.jpg", jpeg(1200, 600));
        nc.putFile("/P/small.jpg", jpeg(100, 50));
        CloudThumbnails cache(work.filePath("c1"), work.filePath("p1"), factory(nc));
        const QImage a = cache.thumbnail(row(nc, "/P/portrait.jpg"));
        QCOMPARE(a.size(), QSize(200, 400));
        const QImage b = cache.thumbnail(row(nc, "/P/land.jpg"));
        QCOMPARE(b.size(), QSize(400, 200));
        QCOMPARE(cache.thumbnail(row(nc, "/P/small.jpg")).size(), QSize(100, 50)); // never enlarged
    }
    void cachedByEtag()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpeg(500, 500));
        CloudThumbnails cache(work.filePath("c2"), work.filePath("p2"), factory(nc));
        QVERIFY(!cache.thumbnail(row(nc, "/P/a.jpg")).isNull());
        QCOMPARE(nc.requestCount("GET"), 1);
        QVERIFY(!cache.thumbnail(row(nc, "/P/a.jpg")).isNull());
        QCOMPARE(nc.requestCount("GET"), 1); // from disk
        nc.putFile("/P/a.jpg", jpeg(600, 600)); // new etag
        QVERIFY(!cache.thumbnail(row(nc, "/P/a.jpg")).isNull());
        QCOMPARE(nc.requestCount("GET"), 2);
    }
    void offlineGivesNullAndCachesNothing()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpeg(500, 500));
        CloudThumbnails cache(work.filePath("c3"), work.filePath("p3"), factory(nc));
        const MediaRecord r = row(nc, "/P/a.jpg");
        nc.setOffline(true);
        QVERIFY(cache.thumbnail(r).isNull());
        QCOMPARE(cache.sizeBytes(), qint64(0));
        nc.setOffline(false);
        nc.setStatusOverride(401);
        QVERIFY(cache.thumbnail(r).isNull());
        QVERIFY(!cache.fullFile(r).has_value());
        nc.setStatusOverride(0);
        QVERIFY(!cache.thumbnail(r).isNull()); // nothing broken was remembered
        QVERIFY(cache.sizeBytes() > 0);
    }
    void brokenImageDataGivesNull()
    {
        FakeNextcloud nc;
        nc.putFile("/P/bad.jpg", "this is not a jpeg");
        CloudThumbnails cache(work.filePath("c4"), work.filePath("p4"), factory(nc));
        QVERIFY(cache.thumbnail(row(nc, "/P/bad.jpg")).isNull());
    }
    void fullFileIsFreshEveryTime()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpeg(300, 200));
        CloudThumbnails cache(work.filePath("c5"), work.filePath("p5"), factory(nc));
        const MediaRecord r = row(nc, "/P/a.jpg");
        QVERIFY(!cache.thumbnail(r).isNull()); // the thumbnail cache must not serve the full view
        nc.clearRequests();
        const auto p1 = cache.fullFile(r);
        const auto p2 = cache.fullFile(r);
        QVERIFY(p1 && p2);
        QCOMPARE(nc.requestCount("GET"), 2);
        QVERIFY(p1->endsWith(".jpg"));
        QCOMPARE(QImage(*p1).size(), QSize(300, 200));
    }
    void clearEmptiesCache()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpeg(300, 200));
        CloudThumbnails cache(work.filePath("c6"), work.filePath("p6"), factory(nc));
        cache.thumbnail(row(nc, "/P/a.jpg"));
        cache.fullFile(row(nc, "/P/a.jpg"));
        QVERIFY(cache.sizeBytes() > 0);
        cache.clear();
        QCOMPARE(cache.sizeBytes(), qint64(0));
    }
    void keepPermanentlyUsesTheDataDirectory()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", jpeg(300, 200));
        CloudThumbnails cache(work.filePath("c7"), work.filePath("p7"), factory(nc));
        cache.setKeepPermanently(true);
        cache.thumbnail(row(nc, "/P/a.jpg"));
        QVERIFY(!QDir(work.filePath("p7")).entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty());
        QVERIFY(!QDir(work.filePath("c7/thumbs")).exists()); // nothing in the clearable cache
        nc.clearRequests();
        QVERIFY(!cache.thumbnail(row(nc, "/P/a.jpg")).isNull());
        QCOMPARE(nc.requestCount("GET"), 0);
    }
    void videoSidecarIsReadWhenPresent()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", QByteArray(100, 'v'));
        nc.putFile("/V/other.mp4", QByteArray(100, 'w'));
        nc.putFile("/V/.thumb_clip.mp4.jpg", jpeg(640, 360));
        CloudThumbnails cache(work.filePath("c8"), work.filePath("p8"), factory(nc));
        const QImage t = cache.thumbnail(row(nc, "/V/clip.mp4", MediaType::Video));
        QCOMPARE(t.size(), QSize(400, 225));
        QVERIFY(cache.thumbnail(row(nc, "/V/other.mp4", MediaType::Video)).isNull()); // no sidecar: placeholder in the UI
        QCOMPARE(nc.requestCount("GET"), 2); // the video itself is never downloaded for its thumbnail
        QVERIFY(nc.requests().last().path.contains(".thumb_other.mp4.jpg"));
    }
};

QTEST_GUILESS_MAIN(tst_CloudThumbs)
#include "tst_cloudthumbs.moc"
