#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>
#include <fcntl.h>
#include <sys/stat.h>

#include "FileTimes.h"
#include "XmpTags.h"

Q_DECLARE_METATYPE(XmpWriteResult)

class tst_XmpTags : public QObject
{
    Q_OBJECT
    QTemporaryDir work;

    QString makeImage(const QString &name)
    {
        const QString p = work.filePath(name);
        QImage img(60, 40, QImage::Format_RGB32);
        img.fill(Qt::red);
        Q_ASSERT(img.save(p));
        return p;
    }
    static QByteArray hash(const QString &p)
    {
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
    }
    static QStringList sorted(QStringList l)
    {
        l.sort();
        return l;
    }
    // Direct exiv2 access, independent from the code under test
    static void withXmp(const QString &path, const std::function<void(Exiv2::XmpData &)> &fn)
    {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        fn(image->xmpData());
        image->writeMetadata();
    }
    static void addAutoTag(const QString &path, const QString &label, double confidence)
    {
        XmpTags::read(path); // makes sure the namespace is registered
        withXmp(path, [&](Exiv2::XmpData &x) {
            x["Xmp.galgal.Tags"] = Exiv2::XmpTextValue().toString();
            x.erase(x.findKey(Exiv2::XmpKey("Xmp.galgal.Tags")));
            Exiv2::Value::UniquePtr bag = Exiv2::Value::create(Exiv2::xmpBag);
            x.add(Exiv2::XmpKey("Xmp.galgal.Tags"), bag.get());
            x["Xmp.galgal.Tags[1]/galgal:Label"] = label.toStdString();
            x["Xmp.galgal.Tags[1]/galgal:Confidence"] = QString::number(confidence).toStdString();
        });
    }

private Q_SLOTS:
    void initTestCase() { Exiv2::LogMsg::setLevel(Exiv2::LogMsg::mute); }

    void roundTripOddNames_data()
    {
        QTest::addColumn<QString>("file");
        QTest::newRow("jpeg") << "a.jpg";
        QTest::newRow("png") << "a.png";
        QTest::newRow("webp") << "a.webp";
        QTest::newRow("tiff") << "a.tif";
    }
    void roundTripOddNames()
    {
        QFETCH(QString, file);
        const QString p = makeImage(file);
        const QStringList names{"Urlaub", "a & b", "<tag>", "\"quoted\"", "it's", "Ärger über Öl", "🏖️ Strand", QString(300, 'x')};
        QCOMPARE(XmpTags::writeManual(p, names, "1.0"), XmpWriteResult::Ok);
        const auto data = XmpTags::read(p);
        QCOMPARE(sorted(XmpTags::manualTags(data)), sorted(names));
        QCOMPARE(sorted(data.subjects), sorted(names));
        QCOMPARE(data.galgalTags.size(), names.size());
        QCOMPARE(data.galgalTags[0].appVersion, QString("1.0"));
        QVERIFY(!data.galgalTags[0].confidence);
    }
    void mtimePreserved()
    {
        const QString p = makeImage("m.jpg");
        const timespec ts[2] = {{1600000000, 123456789}, {1577836800, 987654321}};
        QCOMPARE(utimensat(AT_FDCWD, QFile::encodeName(p).constData(), ts, 0), 0);
        const auto before = *FileTimes::save(p);
        QCOMPARE(XmpTags::writeManual(p, {"Oma"}, "1.0"), XmpWriteResult::Ok);
        const auto after = *FileTimes::save(p);
        QCOMPARE(after.mtime.tv_sec, before.mtime.tv_sec);
        QCOMPARE(after.mtime.tv_nsec, before.mtime.tv_nsec);
        QCOMPARE(after.atime.tv_sec, before.atime.tv_sec);
        QCOMPARE(after.atime.tv_nsec, before.atime.tv_nsec);
    }
    void foreignXmpIsPreserved()
    {
        const QString p = makeImage("f.jpg");
        withXmp(p, [](Exiv2::XmpData &x) {
            x["Xmp.xmp.Rating"] = 4;
            Exiv2::Value::UniquePtr h = Exiv2::Value::create(Exiv2::xmpBag);
            h->read("Orte|Berlin");
            x.add(Exiv2::XmpKey("Xmp.lr.hierarchicalSubject"), h.get());
            Exiv2::Value::UniquePtr d = Exiv2::Value::create(Exiv2::xmpBag);
            d->read("Orte/Berlin");
            x.add(Exiv2::XmpKey("Xmp.digiKam.TagsList"), d.get());
        });
        QCOMPARE(XmpTags::writeManual(p, {"Oma"}, "1.0"), XmpWriteResult::Ok);
        auto image = Exiv2::ImageFactory::open(p.toStdString());
        image->readMetadata();
        Exiv2::XmpData &x = image->xmpData();
        QCOMPARE(QString::fromStdString(x["Xmp.xmp.Rating"].toString()), QString("4"));
        QCOMPARE(QString::fromStdString(x["Xmp.lr.hierarchicalSubject"].toString()), QString("Orte|Berlin"));
        QCOMPARE(QString::fromStdString(x["Xmp.digiKam.TagsList"].toString()), QString("Orte/Berlin"));
        // and a second write does not drop them either
        QCOMPARE(XmpTags::writeManual(p, {}, "1.0"), XmpWriteResult::Ok);
        auto again = Exiv2::ImageFactory::open(p.toStdString());
        again->readMetadata();
        QVERIFY(again->xmpData().findKey(Exiv2::XmpKey("Xmp.lr.hierarchicalSubject")) != again->xmpData().end());
    }
    void autoTagsSurviveManualWrite()
    {
        const QString p = makeImage("s.jpg");
        addAutoTag(p, "Strand", 0.7);
        QCOMPARE(XmpTags::writeManual(p, {"Oma"}, "2.0"), XmpWriteResult::Ok);
        const auto d = XmpTags::read(p);
        QCOMPARE(d.subjects, QStringList{"Oma"});
        QCOMPARE(XmpTags::manualTags(d), QStringList{"Oma"});
        bool found = false;
        for (const auto &t : d.galgalTags) {
            if (t.label == "Strand") {
                found = true;
                QVERIFY(t.confidence && qFuzzyCompare(*t.confidence, 0.7));
            }
        }
        QVERIFY(found);
        QCOMPARE(d.galgalTags.size(), 2);
    }
    void keepAutoDropsAutoTagsTheDatabaseNoLongerHas()
    {
        const QString p = makeImage("k.jpg");
        addAutoTag(p, "Strand", 0.7);
        // the user removed "Strand" in galgal: the file must lose it too, and nothing new is added
        QCOMPARE(XmpTags::writeManual(p, {"Oma"}, "2.0", QStringList{"Katze"}), XmpWriteResult::Ok);
        const auto d = XmpTags::read(p);
        QCOMPARE(d.galgalTags.size(), 1);
        QCOMPARE(d.galgalTags[0].label, QString("Oma"));
        // an auto tag that is still wanted stays
        withXmp(p, [](Exiv2::XmpData &x) {
            x["Xmp.galgal.Tags[2]/galgal:Label"] = "Hund";
            x["Xmp.galgal.Tags[2]/galgal:Confidence"] = "0.9";
        });
        QCOMPARE(XmpTags::writeManual(p, {"Oma"}, "2.0", QStringList{"hund"}), XmpWriteResult::Ok);
        QCOMPARE(XmpTags::read(p).galgalTags.size(), 2);
    }
    void writeIsAtomicAndNeedsAWritableFolder()
    {
        QTemporaryDir d;
        const QString p = d.filePath("a.jpg");
        QImage img(20, 20, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(p));
        QVERIFY(QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup));
        const auto permissions = QFileInfo(p).permissions();
        QCOMPARE(XmpTags::writeManual(p, {"Oma"}, "1"), XmpWriteResult::Ok);
        // no temp leftovers, permissions kept
        QCOMPARE(QDir(d.path()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"a.jpg"});
        QCOMPARE(QFileInfo(p).permissions(), permissions);
        // read-only folder: the file cannot be replaced safely, so it stays byte-identical and is reported
        const QByteArray before = hash(p);
        QVERIFY(QFile::setPermissions(d.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const XmpWriteResult r = XmpTags::writeManual(p, {"Opa"}, "1");
        QVERIFY(QFile::setPermissions(d.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        QCOMPARE(r, XmpWriteResult::ReadOnly);
        QCOMPARE(hash(p), before);
    }
    void removingManualTagRemovesBoth()
    {
        const QString p = makeImage("r.png");
        QCOMPARE(XmpTags::writeManual(p, {"A", "B"}, "1.0"), XmpWriteResult::Ok);
        QCOMPARE(XmpTags::writeManual(p, {"A"}, "1.0"), XmpWriteResult::Ok);
        const auto d = XmpTags::read(p);
        QCOMPARE(d.subjects, QStringList{"A"});
        QCOMPARE(d.galgalTags.size(), 1);
        QCOMPARE(d.galgalTags[0].label, QString("A"));
        QCOMPARE(XmpTags::writeManual(p, {}, "1.0"), XmpWriteResult::Ok);
        const auto e = XmpTags::read(p);
        QVERIFY(e.subjects.isEmpty() && e.galgalTags.isEmpty());
    }
    void readsPhoneAppPacket()
    {
        const QString p = makeImage("phone.jpg");
        QFile f(QStringLiteral(SOURCE_DIR "/data/phone-xmp.xml"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const std::string packet = f.readAll().toStdString();
        auto image = Exiv2::ImageFactory::open(p.toStdString());
        image->readMetadata();
        QCOMPARE(Exiv2::XmpParser::decode(image->xmpData(), packet), 0);
        image->writeMetadata();

        const auto d = XmpTags::read(p);
        QCOMPARE(d.galgalTags.size(), 2);
        QCOMPARE(d.galgalTags[0].label, QString("Strand & Meer"));
        QVERIFY(d.galgalTags[0].confidence && qFuzzyCompare(*d.galgalTags[0].confidence, 0.87));
        QCOMPARE(d.galgalTags[0].appVersion, QString("1.4.0"));
        QCOMPARE(d.galgalTags[1].label, QString("Oma"));
        QVERIFY(!d.galgalTags[1].confidence);
        QCOMPARE(XmpTags::manualTags(d), QStringList{"Oma"});
        // the phone's own Faces list is not MWG: no names from there
        QVERIFY(d.faceNames.isEmpty());
    }
    void readsMwgFaceNames()
    {
        const QString p = makeImage("mwg.jpg");
        withXmp(p, [](Exiv2::XmpData &x) {
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList"] = "";
            x.erase(x.findKey(Exiv2::XmpKey("Xmp.mwg-rs.Regions/mwg-rs:RegionList")));
            Exiv2::Value::UniquePtr bag = Exiv2::Value::create(Exiv2::xmpBag);
            x.add(Exiv2::XmpKey("Xmp.mwg-rs.Regions/mwg-rs:RegionList"), bag.get());
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Name"] = "Oma";
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Type"] = "Face";
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/mwg-rs:Name"] = "Bello";
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/mwg-rs:Type"] = "Pet";
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[3]/mwg-rs:Name"] = "Anna";
            x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[3]/mwg-rs:Type"] = "Face";
        });
        QCOMPARE(sorted(XmpTags::read(p).faceNames), (QStringList{"Anna", "Oma"}));
    }
    void unsupportedAndReadOnly()
    {
        for (const char *name : {"x.heic", "x.gif", "x.mp4"}) {
            const QString p = work.filePath(name);
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("not really");
            f.close();
            QVERIFY(!XmpTags::supportsWriting(p));
            QCOMPARE(XmpTags::writeManual(p, {"A"}, "1"), XmpWriteResult::Unsupported);
        }
        QVERIFY(XmpTags::supportsWriting("/x/a.JPG"));
        QVERIFY(XmpTags::supportsWriting("/x/a.webp"));
        const QString p = makeImage("ro.jpg");
        const QByteArray before = hash(p);
        QVERIFY(QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        QCOMPARE(XmpTags::writeManual(p, {"A"}, "1"), XmpWriteResult::ReadOnly);
        QCOMPARE(hash(p), before);
    }
    void brokenFileFails()
    {
        const QString p = work.filePath("garbage.jpg");
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("this is not a jpeg at all");
        f.close();
        const QByteArray before = hash(p);
        QCOMPARE(XmpTags::writeManual(p, {"A"}, "1"), XmpWriteResult::Failed);
        QCOMPARE(hash(p), before);
        QVERIFY(XmpTags::read(p).subjects.isEmpty());
        QVERIFY(!XmpTags::read(p).ok); // a read error is not "no tags"
        QVERIFY(!XmpTags::read(work.filePath("missing.jpg")).ok);
        QVERIFY(XmpTags::read(makeImage("fine.jpg")).ok);
    }
};

QTEST_GUILESS_MAIN(tst_XmpTags)
#include "tst_xmptags.moc"
