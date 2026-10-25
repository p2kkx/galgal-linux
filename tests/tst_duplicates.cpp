#include <QElapsedTimer>
#include <QImage>
#include <QPainter>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>
#include <random>

#include "Database.h"
#include "DuplicateFinder.h"
#include "MediaRepository.h"
#include "PerceptualHash.h"

namespace {
// a picture with structure: coloured blocks from a seed
QImage pattern(unsigned seed, int w = 180, int h = 120)
{
    std::mt19937 g(seed);
    QImage img(w, h, QImage::Format_RGB32);
    QPainter p(&img);
    const int cols = 9, rows = 8;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            const int v = int(g() % 256);
            p.fillRect(x * w / cols, y * h / rows, w / cols + 1, h / rows + 1, QColor(v, (v * 3) % 256, 255 - v));
        }
    }
    return img;
}
QImage noisy(const QImage &src, int amount, unsigned seed)
{
    QImage out = src;
    std::mt19937 g(seed);
    for (int y = 0; y < out.height(); ++y) {
        for (int x = 0; x < out.width(); ++x) {
            const QColor c(out.pixel(x, y));
            auto adj = [&](int v) { return qBound(0, v + int(g() % (2 * amount + 1)) - amount, 255); };
            out.setPixelColor(x, y, QColor(adj(c.red()), adj(c.green()), adj(c.blue())));
        }
    }
    return out;
}
}

class tst_Duplicates : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    QHash<QString, QImage> images; // by file name

    qint64 add(const QString &name, const QImage &img, const QString &folder = "/x", int source = 0, int orientation = 1, qint64 size = 1000)
    {
        images.insert(name, img);
        MediaRecord r;
        r.path = folder + "/" + name;
        r.folder = folder;
        r.name = name;
        r.size = size;
        r.mtimeMs = 1000;
        r.width = img.width();
        r.height = img.height();
        r.orientation = orientation;
        r.type = MediaType::Photo;
        r.source = source;
        return MediaRepository().upsert(r);
    }
    DuplicateFinder finder()
    {
        return DuplicateFinder([this](const MediaRecord &r) -> std::optional<QImage> {
            if (!images.contains(r.name)) {
                return std::nullopt;
            }
            return images.value(r.name);
        });
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(Database::open(work.filePath(QString("d%1.db").arg(++counter))));
        images.clear();
    }

    void dHashIsStableAcrossScaleAndSmallNoise()
    {
        const QImage a = pattern(1);
        const auto h = PerceptualHash::dHash(a);
        QVERIFY(h);
        QVERIFY(PerceptualHash::hamming(*h, *PerceptualHash::dHash(a.scaled(90, 60, Qt::IgnoreAspectRatio, Qt::SmoothTransformation))) <= 5);
        QVERIFY(PerceptualHash::hamming(*h, *PerceptualHash::dHash(noisy(a, 3, 7))) <= 5);
        QVERIFY(PerceptualHash::hamming(*h, *PerceptualHash::dHash(pattern(2))) > 10); // another picture
        QCOMPARE(PerceptualHash::hamming(0, ~quint64(0)), 64);
        QCOMPARE(PerceptualHash::hamming(5, 5), 0);
    }
    void flatImageHasNoHash()
    {
        QImage flat(100, 100, QImage::Format_RGB32);
        flat.fill(Qt::white);
        QVERIFY(!PerceptualHash::dHash(flat));
        QVERIFY(!PerceptualHash::dHash(QImage()));
        QImage tiny(1, 1, QImage::Format_RGB32);
        tiny.fill(Qt::red);
        QVERIFY(!PerceptualHash::dHash(tiny));
        QVERIFY(!PerceptualHash::dHash(noisy(flat, 1, 3))); // almost flat
    }
    void rotatedCopyWithOrientationTagMatches()
    {
        const QImage upright = pattern(4, 160, 100);
        const QString p = work.filePath("tagged.jpg");
        // stored sideways (rotated 90° clockwise) with the EXIF tag that turns it back
        QImage sideways = upright.transformed(QTransform().rotate(90));
        QVERIFY(sideways.save(p, "JPEG", 100));
        auto e = Exiv2::ImageFactory::open(p.toStdString());
        e->readMetadata();
        e->exifData()["Exif.Image.Orientation"] = uint16_t(8); // 8 = rotate 270° to display = undo the 90°
        e->writeMetadata();
        const auto loaded = DuplicateFinder::loadUpright(p);
        QVERIFY(loaded);
        QCOMPARE(loaded->size(), upright.size());
        const auto h1 = PerceptualHash::dHash(upright);
        const auto h2 = PerceptualHash::dHash(*loaded);
        QVERIFY(h1 && h2);
        QVERIFY(PerceptualHash::hamming(*h1, *h2) <= 8); // JPEG loss
    }
    void groupsUseHammingAndAspectRatio()
    {
        const QImage a = pattern(10);
        const qint64 base = add("a.png", a);
        const qint64 near = add("b.png", noisy(a, 2, 1));
        add("c.png", pattern(11));
        // same content, other aspect ratio: never a duplicate
        const QImage stretched = a.scaled(180, 60, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        add("d.png", stretched);
        auto f = finder();
        QCOMPARE(f.hashMissing(nullptr, {}), 4);
        const auto groups = f.groups({});
        QCOMPARE(groups.size(), 1);
        QCOMPARE(QSet<qint64>(groups[0].mediaIds.begin(), groups[0].mediaIds.end()), (QSet<qint64>{base, near}));
    }
    void hammingBoundaryIsFiveBits()
    {
        // exact bit distances by writing the hashes directly
        const qint64 a = add("p.png", pattern(20));
        const qint64 b = add("q.png", pattern(20));
        const qint64 c = add("r.png", pattern(20));
        auto f = finder();
        const quint64 h = 0x0123456789abcdefULL;
        f.storeHash(a, h, analysisStamp(*MediaRepository().get(a)));
        f.storeHash(b, h ^ 0x1fULL, analysisStamp(*MediaRepository().get(b)));      // 5 bits: duplicate
        f.storeHash(c, h ^ 0x3fULL << 20, analysisStamp(*MediaRepository().get(c))); // 6 bits: not
        const auto g = f.groups({});
        QCOMPARE(g.size(), 1);
        QCOMPARE(QSet<qint64>(g[0].mediaIds.begin(), g[0].mediaIds.end()), (QSet<qint64>{a, b}));
    }
    void bestCopyIsHighestResolutionThenSize()
    {
        const QImage big = pattern(30, 360, 240), small = pattern(30, 180, 120);
        const qint64 s = add("small.png", small, "/x", 0, 1, 5000);
        const qint64 b1 = add("big1.png", big, "/x", 0, 1, 2000);
        const qint64 b2 = add("big2.png", big, "/x", 0, 1, 9000);
        auto f = finder();
        f.hashMissing(nullptr, {});
        const auto g = f.groups({});
        QCOMPARE(g.size(), 1);
        QCOMPARE(g[0].mediaIds.size(), 3);
        QCOMPARE(g[0].bestId, b2); // same resolution as big1, larger file
        Q_UNUSED(s);
        Q_UNUSED(b1);
    }
    void linkedLocalAndCloudRowCountsOnce()
    {
        const QImage a = pattern(40);
        add("same.png", a, "/x", 2); // one row that is local and in the cloud
        auto f = finder();
        f.hashMissing(nullptr, {});
        QVERIFY(f.groups({}).isEmpty());
        add("other.png", a, "/y", 0);
        f.hashMissing(nullptr, {});
        QCOMPARE(f.groups({}).size(), 1);
    }
    void cloudPicturesWithoutKnownSizeStillGroup()
    {
        const QImage a = pattern(80);
        add("local.png", a, "/x", 0);
        // a cloud row as the online folder listing creates it: no width/height
        images.insert("cloud.png", a);
        MediaRecord r;
        r.path = "nextcloud:/P/cloud.png";
        r.folder = "nextcloud:/P";
        r.name = "cloud.png";
        r.mtimeMs = 1;
        r.type = MediaType::Photo;
        r.source = 1;
        const qint64 cloud = MediaRepository().upsert(r);
        auto f = finder();
        QCOMPARE(f.hashMissing(nullptr, {}), 2);
        const auto g = f.groups({});
        QCOMPARE(g.size(), 1);
        QVERIFY(g[0].mediaIds.contains(cloud));
    }
    void temporaryRowsOfOpenedFilesAreNotReported()
    {
        const QImage a = pattern(81);
        add("one.png", a, "/x");
        const qint64 ext = add("two.png", a, "/y");
        MediaRepository().markExternal(ext);
        auto f = finder();
        f.hashMissing(nullptr, {});
        QVERIFY(f.groups({}).isEmpty());
    }
    void excludedAndHiddenFoldersAreSkipped()
    {
        const QImage a = pattern(50);
        add("a.png", a, "/pics");
        add("b.png", a, "/pics/excluded/sub");
        add("c.png", a, "/pics/.hidden");
        auto f = finder();
        f.hashMissing(nullptr, {});
        QVERIFY(f.groups({"/pics/excluded"}).isEmpty());
        add("d.png", a, "/pics/other");
        f.hashMissing(nullptr, {});
        const auto g = f.groups({"/pics/excluded"});
        QCOMPARE(g.size(), 1);
        QCOMPARE(g[0].mediaIds.size(), 2); // a.png and d.png
    }
    void unreadableAndZeroByteFilesAreSkippedNotFatal()
    {
        const qint64 broken = add("broken.png", QImage());
        images.remove("broken.png"); // the provider has no image for it
        add("ok1.png", pattern(60));
        add("ok2.png", pattern(60));
        auto f = finder();
        f.hashMissing(nullptr, {});
        const auto g = f.groups({});
        QCOMPARE(g.size(), 1);
        QVERIFY(!g[0].mediaIds.contains(broken));
        // not retried at every run
        int calls = 0;
        DuplicateFinder counting([&](const MediaRecord &) -> std::optional<QImage> { ++calls; return std::nullopt; });
        QCOMPARE(counting.hashMissing(nullptr, {}), 0);
        QCOMPARE(calls, 0);
    }
    void changedFileIsRehashed()
    {
        const qint64 id = add("a.png", pattern(70));
        auto f = finder();
        QCOMPARE(f.hashMissing(nullptr, {}), 1);
        QCOMPARE(f.hashMissing(nullptr, {}), 0);
        MediaRecord r = *MediaRepository().get(id);
        r.mtimeMs = 2000;
        MediaRepository().upsert(r);
        QCOMPARE(f.hashMissing(nullptr, {}), 1);
    }
    void cancelKeepsHashesDone()
    {
        for (int i = 0; i < 6; ++i) {
            add(QString("i%1.png").arg(i), pattern(100 + i));
        }
        std::atomic_bool cancel{false};
        auto f = finder();
        const int done = f.hashMissing(&cancel, [&](int d, int) { if (d == 3) cancel = true; });
        QCOMPARE(done, 3);
        cancel = false;
        QCOMPARE(f.hashMissing(&cancel, {}), 3);
    }
    void fiftyThousandHashesGroupFast()
    {
        QSqlDatabase db = Database::connection();
        db.transaction();
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO media(path, folder, name, size, mtime_ms, ctime_ms, birth_ms, smart_ms, width, height, media_type, phash, phash_stamp) VALUES (?, '/x', ?, 1, 1, 1, 1, 1, 100, 100, 0, ?, ?)");
        std::mt19937_64 g(5);
        QList<quint64> hashes;
        for (int i = 0; i < 50000; ++i) {
            const quint64 h = (i % 500 == 1 && i > 0) ? hashes[i - 1] ^ (1ULL << (i % 64)) : g(); // every 500th is a near copy of its predecessor
            hashes << h;
            ins.addBindValue(QString("/x/%1.jpg").arg(i));
            ins.addBindValue(QString("%1.jpg").arg(i));
            ins.addBindValue(qint64(h));
            ins.addBindValue(qint64(0));
            QVERIFY(ins.exec());
        }
        db.commit();
        // stamps: the rows were written with phash_stamp 0, so tell the finder to trust them
        QSqlQuery(db).exec("UPDATE media SET phash_stamp = mtime_ms * 31 + width * 7919 + height * 104729 + orientation");
        DuplicateFinder f([](const MediaRecord &) -> std::optional<QImage> { return std::nullopt; });
        QElapsedTimer t;
        t.start();
        const auto groups = f.groups({});
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 2000, qPrintable(QString("%1 ms").arg(ms)));
        QCOMPARE(groups.size(), 100);
        qInfo() << "50000 hashes grouped in" << ms << "ms";
    }
};

QTEST_GUILESS_MAIN(tst_Duplicates)
#include "tst_duplicates.moc"
