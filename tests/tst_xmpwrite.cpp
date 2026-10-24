#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>

#include "XmpTags.h"

class tst_XmpWrite : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;

    QString makeJpeg(const QString &name)
    {
        const QString p = dir.filePath(name);
        QImage img(200, 100, QImage::Format_RGB32);
        img.fill(Qt::gray);
        img.save(p, "JPEG");
        return p;
    }
    static void foreign(const QString &path)
    {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        Exiv2::XmpData &x = image->xmpData();
        x["Xmp.dc.creator"] = "Somebody Else";
        x["Xmp.dc.title"] = "Holiday";
        image->setXmpData(x);
        image->writeMetadata();
    }
    static void foreignRegions(const QString &path)
    {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        Exiv2::XmpData &x = image->xmpData();
        Exiv2::Value::UniquePtr bag = Exiv2::Value::create(Exiv2::xmpBag);
        x.add(Exiv2::XmpKey("Xmp.mwg-rs.Regions/mwg-rs:RegionList"), bag.get());
        const std::string r1 = "Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/";
        x[r1 + "mwg-rs:Name"] = "Pet";
        x[r1 + "mwg-rs:Type"] = "Pet";
        x[r1 + "mwg-rs:Area/stArea:x"] = "0.8";
        x[r1 + "mwg-rs:Area/stArea:y"] = "0.8";
        x[r1 + "mwg-rs:Area/stArea:w"] = "0.1";
        x[r1 + "mwg-rs:Area/stArea:h"] = "0.1";
        x[r1 + "mwg-rs:Area/stArea:unit"] = "normalized";
        const std::string r2 = "Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/";
        x[r2 + "mwg-rs:Name"] = "Other App Face";
        x[r2 + "mwg-rs:Type"] = "Face";
        x[r2 + "mwg-rs:Area/stArea:x"] = "0.1";
        x[r2 + "mwg-rs:Area/stArea:y"] = "0.1";
        x[r2 + "mwg-rs:Area/stArea:w"] = "0.1";
        x[r2 + "mwg-rs:Area/stArea:h"] = "0.1";
        x[r2 + "mwg-rs:Area/stArea:unit"] = "normalized";
        image->setXmpData(x);
        image->writeMetadata();
    }
    static QString xmpValue(const QString &path, const char *key)
    {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        const auto it = image->xmpData().findKey(Exiv2::XmpKey(key));
        return it == image->xmpData().end() ? QString() : QString::fromStdString(it->toString());
    }

private Q_SLOTS:
    void writeAutoKeepsManualAndForeignXmp()
    {
        const QString p = makeJpeg("a.jpg");
        foreign(p);
        QCOMPARE(XmpTags::writeManual(p, {"Oma", "Urlaub"}, "1.0"), XmpWriteResult::Ok);
        QCOMPARE(XmpTags::writeAuto(p, {{"dog", 0.9, "net-1"}, {"grass", 0.55, "net-1"}}, "net-1"), XmpWriteResult::Ok);
        auto d = XmpTags::read(p);
        QCOMPARE(d.subjects, (QStringList{"Oma", "Urlaub"}));
        QCOMPARE(XmpTags::manualTags(d), (QStringList{"Oma", "Urlaub"}));
        QCOMPARE(d.galgalTags.size(), 4);
        QCOMPARE(xmpValue(p, "Xmp.dc.creator"), QString("Somebody Else"));
        // a second call replaces the AUTO entries only
        QCOMPARE(XmpTags::writeAuto(p, {{"cat", 0.7, "net-1"}}, "net-1"), XmpWriteResult::Ok);
        d = XmpTags::read(p);
        QStringList autos;
        for (const auto &t : d.galgalTags) {
            if (t.confidence) {
                autos << t.label;
            }
        }
        QCOMPARE(autos, QStringList{"cat"});
        QCOMPARE(XmpTags::manualTags(d), (QStringList{"Oma", "Urlaub"}));
        // an entry without confidence in the list is not an AUTO tag and is not written
        QCOMPARE(XmpTags::writeAuto(p, {{"manualish", std::nullopt, ""}}, "net-1"), XmpWriteResult::Ok);
        QCOMPARE(XmpTags::manualTags(XmpTags::read(p)), (QStringList{"Oma", "Urlaub"}));
        QCOMPARE(XmpTags::writeAuto(dir.filePath("x.bmp"), {}, "v"), XmpWriteResult::Unsupported);
    }
    void writeFaceNamesKeepsForeignRegions()
    {
        const QString p = makeJpeg("b.jpg");
        foreignRegions(p);
        const QList<FaceRegion> ours{{"Oma", QRectF(0.3, 0.2, 0.2, 0.3)}, {"Opa", QRectF(0.6, 0.2, 0.2, 0.3)}};
        QCOMPARE(XmpTags::writeFaceNames(p, ours), XmpWriteResult::Ok);
        auto d = XmpTags::read(p);
        QVERIFY(d.faceNames.contains("Oma"));
        QVERIFY(d.faceNames.contains("Opa"));
        QVERIFY(d.faceNames.contains("Other App Face")); // other apps' faces stay
        QCOMPARE(xmpValue(p, "Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Name"), QString("Pet")); // so does the pet
        // writing the same names again does not pile up duplicates
        QCOMPARE(XmpTags::writeFaceNames(p, ours), XmpWriteResult::Ok);
        d = XmpTags::read(p);
        QCOMPARE(d.faceNames.count("Oma"), 1);
        QCOMPARE(d.faceNames.size(), 3);
        // a face that matches another app's region by position gets the name instead of a second region
        QCOMPARE(XmpTags::writeFaceNames(p, {{"Renamed", QRectF(0.05, 0.05, 0.1, 0.1)}}), XmpWriteResult::Ok); // centre (0.1, 0.1) = the other app's region
        d = XmpTags::read(p);
        QVERIFY(d.faceNames.contains("Renamed"));
        QVERIFY(!d.faceNames.contains("Other App Face"));
        QCOMPARE(d.faceNames.size(), 3);
    }
    void writeKeepsTheFileTimes()
    {
        const QString p = makeJpeg("c.jpg");
        const QDateTime past = QDateTime::fromSecsSinceEpoch(1'500'000'000);
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(past, QFileDevice::FileModificationTime));
        f.close();
        QCOMPARE(XmpTags::writeFaceNames(p, {{"Oma", QRectF(0.3, 0.2, 0.2, 0.3)}}), XmpWriteResult::Ok);
        QCOMPARE(QFileInfo(p).lastModified().toSecsSinceEpoch(), past.toSecsSinceEpoch());
        QCOMPARE(XmpTags::writeFaceNames(dir.filePath("none.jpg"), {{"Oma", QRectF(0, 0, 0.1, 0.1)}}), XmpWriteResult::Failed);
        QCOMPARE(XmpTags::writeFaceNames(dir.filePath("x.heic"), {}), XmpWriteResult::Unsupported);
    }
};

QTEST_GUILESS_MAIN(tst_XmpWrite)
#include "tst_xmpwrite.moc"
