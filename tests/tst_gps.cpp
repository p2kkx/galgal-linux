#include <QDir>
#include <QImage>
#include <QtConcurrent>
#include <atomic>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>

#include "Database.h"
#include "GpsWriter.h"
#include "MapController.h"
#include "MediaRepository.h"
#include "MetadataReader.h"

class tst_Gps : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    QString jpeg(const QString &name)
    {
        const QString p = work.filePath(name);
        QImage img(120, 80, QImage::Format_RGB32);
        img.fill(Qt::cyan);
        img.save(p, "JPEG");
        auto e = Exiv2::ImageFactory::open(p.toStdString());
        e->readMetadata();
        e->exifData()["Exif.Image.Make"] = "TestCam";
        e->exifData()["Exif.Photo.DateTimeOriginal"] = "2020:05:06 07:08:09";
        e->writeMetadata();
        return p;
    }
    qint64 row(const QString &path, int source = 0)
    {
        MediaRecord r;
        r.path = path;
        r.folder = work.path();
        r.name = QFileInfo(path).fileName();
        r.size = QFileInfo(path).size();
        r.mtimeMs = 1000;
        r.smartMs = 1000;
        r.type = MediaType::Photo;
        r.source = source;
        return MediaRepository().upsert(r);
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("g%1.db").arg(++counter)))); }

    void gpsWriterRoundTrip()
    {
        const struct { double lat, lon; } cases[] = {{48.5, 9.25}, {-33.8688, 151.2093}, {40.7128, -74.006}, {-22.9068, -43.1729}, {0.5, -0.25}, {89.9999, 179.9999}};
        for (const auto &c : cases) {
            const QString p = jpeg("a.jpg");
            QCOMPARE(GpsWriter::set(p, c.lat, c.lon), XmpWriteResult::Ok);
            const auto m = MetadataReader::read(p);
            QVERIFY(m.lat && m.lon);
            QVERIFY2(qAbs(*m.lat - c.lat) < 1e-4, qPrintable(QString::number(*m.lat)));
            QVERIFY2(qAbs(*m.lon - c.lon) < 1e-4, qPrintable(QString::number(*m.lon)));
        }
    }
    void gpsWriterKeepsOtherExifAndMtime()
    {
        const QString p = jpeg("b.jpg");
        const QDateTime past = QDateTime::fromSecsSinceEpoch(1'400'000'000);
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(past, QFileDevice::FileModificationTime));
        f.close();
        QCOMPARE(GpsWriter::set(p, 48.5, 9.25), XmpWriteResult::Ok);
        QCOMPARE(QFileInfo(p).lastModified().toSecsSinceEpoch(), past.toSecsSinceEpoch());
        auto e = Exiv2::ImageFactory::open(p.toStdString());
        e->readMetadata();
        QCOMPARE(QString::fromStdString(e->exifData()["Exif.Image.Make"].toString()), QString("TestCam"));
        QCOMPARE(QString::fromStdString(e->exifData()["Exif.Photo.DateTimeOriginal"].toString()), QString("2020:05:06 07:08:09"));
        QVERIFY(!QFileInfo::exists(work.filePath(".b.galgal-xmp.jpg"))); // no temp leftovers
    }
    void concurrentWritersToOneFileLoseNothing()
    {
        const QString p = jpeg("race.jpg");
        std::atomic_int failures{0};
        auto gps = QtConcurrent::run([&] {
            for (int i = 0; i < 25; ++i) {
                if (GpsWriter::set(p, 10.0 + i, 20.0) != XmpWriteResult::Ok) {
                    ++failures;
                }
            }
        });
        auto tags = QtConcurrent::run([&] {
            for (int i = 0; i < 25; ++i) {
                if (XmpTags::writeManual(p, {"Oma", "Urlaub"}, "1.0") != XmpWriteResult::Ok) {
                    ++failures;
                }
            }
        });
        auto faces = QtConcurrent::run([&] {
            for (int i = 0; i < 25; ++i) {
                if (XmpTags::writeFaceNames(p, {{"Opa", QRectF(0.3, 0.2, 0.2, 0.3)}}) != XmpWriteResult::Ok) {
                    ++failures;
                }
            }
        });
        gps.waitForFinished();
        tags.waitForFinished();
        faces.waitForFinished();
        QCOMPARE(failures.load(), 0);
        const auto m = MetadataReader::read(p);
        QVERIFY(m.lat && qAbs(*m.lat - 34.0) < 1e-3); // the last GPS write is still there
        const auto x = XmpTags::read(p);
        QCOMPARE(x.subjects, (QStringList{"Oma", "Urlaub"}));
        QVERIFY(x.faceNames.contains("Opa"));
        QStringList leftovers;
        for (const QString &f : QDir(work.path()).entryList(QDir::Files | QDir::Hidden)) {
            if (f.contains("galgal-xmp")) {
                leftovers << f;
            }
        }
        QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(",")));
    }
    void gpsWriterRejectsBadInput()
    {
        const QString p = jpeg("c.jpg");
        QCOMPARE(GpsWriter::set(p, 91, 0), XmpWriteResult::Failed);
        QCOMPARE(GpsWriter::set(p, 0, 181), XmpWriteResult::Failed);
        QCOMPARE(GpsWriter::set(p, std::nan(""), 0), XmpWriteResult::Failed);
        QVERIFY(!MetadataReader::read(p).lat);
    }
    void unsupportedFormatIsReported()
    {
        QFile f(work.filePath("d.heic"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QCOMPARE(GpsWriter::set(work.filePath("d.heic"), 1, 1), XmpWriteResult::Unsupported);
        QCOMPARE(GpsWriter::set(work.filePath("missing.jpg"), 1, 1), XmpWriteResult::Failed);
    }
    void setLocationUpdatesTheRowAtOnce()
    {
        const qint64 a = row(jpeg("e.jpg"));
        const qint64 b = row(jpeg("f.jpg"));
        QFile g(work.filePath("g.heic"));
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.close();
        const qint64 c = row(work.filePath("g.heic"));
        const qint64 cloud = row(jpeg("h.jpg"), 1);
        MapController map;
        QSignalSpy done(&map, &MapController::locationWritten);
        map.setLocation({a, b, c, cloud}, 48.5, 9.25);
        // the database changed before the files did
        QCOMPARE(*MediaRepository().get(a)->lat, 48.5);
        QCOMPARE(*MediaRepository().get(c)->lon, 9.25); // heic: DB only
        QVERIFY(!MediaRepository().get(cloud)->lat.has_value()); // cloud-only rows cannot be edited here
        QVERIFY(done.wait(5000));
        QCOMPARE(done[0][0].toInt(), 2);  // files written
        QCOMPARE(done[0][1].toInt(), 1);  // heic: database only
        QCOMPARE(done[0][2].toInt(), 0);
        QVERIFY(qAbs(*MetadataReader::read(work.filePath("e.jpg")).lat - 48.5) < 1e-4);
    }
    void boundsFilterAndClustersFor()
    {
        auto at = [&](const QString &n, double lat, double lon) {
            const qint64 id = row(jpeg(n));
            MediaRepository().updateGps(id, lat, lon);
            return id;
        };
        const qint64 st = at("s.jpg", 48.78, 9.18);
        const qint64 sy = at("y.jpg", -33.87, 151.2);
        const qint64 nz = at("n.jpg", -36.8, 174.7);
        row(jpeg("none.jpg")); // no position
        MediaFilter f;
        f.bounds = GeoBounds{40, 0, 55, 20};
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 1);
        f.bounds = GeoBounds{-45, 140, -30, -170};  // west > east: across the antimeridian
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 2);
        MapController map;
        const QVariantList all = map.clustersFor(-85, -180, 85, 180, 1);
        int total = 0;
        for (const auto &v : all) {
            total += v.toMap().value("count").toInt();
        }
        QCOMPARE(total, 3);
        const QVariantList zoomed = map.clustersFor(40, 0, 55, 20, 12);
        QCOMPARE(zoomed.size(), 1);
        QCOMPARE(zoomed[0].toMap().value("coverMediaId").toLongLong(), st);
        Q_UNUSED(sy);
        Q_UNUSED(nz);
    }
};

QTEST_GUILESS_MAIN(tst_Gps)
#include "tst_gps.moc"
