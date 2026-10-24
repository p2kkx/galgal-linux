#include <QTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

#include "ThumbnailCache.h"

class tst_Thumbnails : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    QString dataDir;

    static MediaRecord recordFor(const QString &path, MediaType type = MediaType::Photo, int orientation = 1)
    {
        const QFileInfo fi(path);
        MediaRecord r;
        r.path = path;
        r.name = fi.fileName();
        r.size = fi.size();
        r.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        r.orientation = orientation;
        r.type = type;
        return r;
    }

private Q_SLOTS:
    void initTestCase()
    {
        dataDir = work.filePath("data");
        QCOMPARE(QProcess::execute(QStringLiteral(SOURCE_DIR "/data/make-testdata.sh"), {dataDir}), 0);
    }

    void photoThumbnailRespectsOrientation()
    {
        ThumbnailCache cache(work.filePath("c1"));
        const QImage img = cache.load(recordFor(dataDir + "/photo.jpg", MediaType::Photo, 6));
        QVERIFY(!img.isNull());
        QVERIFY(img.height() > img.width()); // 600x400 landscape, orientation 6 -> portrait
        QCOMPARE(qMax(img.width(), img.height()), 400);
    }

    void secondLoadHitsCache()
    {
        ThumbnailCache cache(work.filePath("c2"));
        const MediaRecord r = recordFor(dataDir + "/photo.jpg", MediaType::Photo, 6);
        cache.load(r);
        const QString path = cache.cachedPath(r);
        QVERIFY(QFile::exists(path));
        const QDateTime before = QFileInfo(path).lastModified();
        const int decodes = ThumbnailCache::decodeCount();
        QTest::qWait(20);
        QVERIFY(!cache.load(r).isNull());
        QCOMPARE(QFileInfo(path).lastModified(), before);
        QCOMPARE(ThumbnailCache::decodeCount(), decodes);
    }

    void videoThumbnailFromFrame()
    {
        ThumbnailCache cache(work.filePath("c3"));
        const QImage img = cache.load(recordFor(dataDir + "/clip.mp4", MediaType::Video));
        QVERIFY(!img.isNull());
        QCOMPARE(img.width(), 400); // 320x240 video scaled up to 400 on the long edge
        QVERIFY(QFile::exists(cache.cachedPath(recordFor(dataDir + "/clip.mp4", MediaType::Video))));
    }

    void brokenFilesGivePlaceholder()
    {
        ThumbnailCache cache(work.filePath("c4"));
        QFile empty(work.filePath("empty.jpg"));
        QVERIFY(empty.open(QIODevice::WriteOnly));
        empty.close();
        QFile src(dataDir + "/photo.jpg");
        QVERIFY(src.open(QIODevice::ReadOnly));
        QFile cut(work.filePath("cut.jpg"));
        QVERIFY(cut.open(QIODevice::WriteOnly));
        cut.write(src.read(100));
        cut.close();
        for (const QString &p : {work.filePath("empty.jpg"), work.filePath("cut.jpg")}) {
            const MediaRecord r = recordFor(p);
            QVERIFY(!cache.load(r).isNull());
            QVERIFY2(QFile::exists(cache.cachedPath(r) + QStringLiteral(".fail")) || QFile::exists(cache.cachedPath(r).chopped(4) + QStringLiteral(".fail")),
                     qPrintable(p));
            const int decodes = ThumbnailCache::decodeCount();
            QVERIFY(!cache.load(r).isNull());
            QCOMPARE(ThumbnailCache::decodeCount(), decodes); // no retry
        }
    }

    void invalidateRemovesEntry()
    {
        ThumbnailCache cache(work.filePath("c5"));
        const MediaRecord r = recordFor(dataDir + "/pic.png");
        cache.load(r);
        QVERIFY(QFile::exists(cache.cachedPath(r)));
        cache.invalidate(r);
        QVERIFY(!QFile::exists(cache.cachedPath(r)));
    }
};

QTEST_GUILESS_MAIN(tst_Thumbnails)
#include "tst_thumbnails.moc"
