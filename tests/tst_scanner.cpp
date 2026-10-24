#include <QTest>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <atomic>
#include <exiv2/exiv2.hpp>
#include <QSqlQuery>

#include "Database.h"
#include "LibraryScanner.h"
#include "MediaRepository.h"
#include "TagRepository.h"
#include "XmpTags.h"

class tst_Scanner : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    QString dataDir;
    int counter = 0;

    // Fresh library directory with the three test files and a fresh database.
    QString freshLibrary()
    {
        const QString lib = work.filePath(QStringLiteral("lib%1").arg(++counter));
        QDir().mkpath(lib);
        for (const char *f : {"photo.jpg", "pic.png", "clip.mp4"}) {
            QFile::copy(dataDir + "/" + f, lib + "/" + f);
        }
        QFile notes(lib + "/notes.txt");
        notes.open(QIODevice::WriteOnly);
        notes.write("hi");
        notes.close();
        Database::open(work.filePath(QStringLiteral("db%1.db").arg(counter)));
        return QFileInfo(lib).canonicalFilePath();
    }

private Q_SLOTS:
    void initTestCase()
    {
        dataDir = work.filePath("data");
        QCOMPARE(QProcess::execute(QStringLiteral(SOURCE_DIR "/data/make-testdata.sh"), {dataDir}), 0);
    }

    void fullScanIndexesAllSupportedFiles()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        const ScanResult r = scanner.scan({{lib}});
        QCOMPARE(r.added, 3);
        MediaRepository repo;
        QCOMPARE(repo.list(SortMode::Name, false).size(), 3);
        const auto byPath = repo.byFolderPrefix(lib);
        const MediaRecord jpg = byPath.value(lib + "/photo.jpg");
        QVERIFY(jpg.exifTakenMs.has_value());
        QCOMPARE(jpg.orientation, 6);
        QVERIFY(jpg.lat && jpg.lon);
        QVERIFY(qAbs(*jpg.lat - 52.5) < 0.001);
        QVERIFY(qAbs(*jpg.lon - 13.25) < 0.001);
        QCOMPARE(jpg.width, 600);
        const MediaRecord mp4 = byPath.value(lib + "/clip.mp4");
        QCOMPARE(mp4.type, MediaType::Video);
        QVERIFY(qAbs(mp4.durationMs - 2000) < 300);
        QCOMPARE(mp4.width, 320);
    }

    void deltaScanOnlyTouchesChanged()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        scanner.scan({{lib}});
        ScanResult r = scanner.scan({{lib}});
        QCOMPARE(r.added, 0);
        QCOMPARE(r.updated, 0);
        QFile f(lib + "/pic.png");
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(QDateTime::currentDateTime().addDays(-3), QFileDevice::FileModificationTime));
        f.close();
        r = scanner.scan({{lib}});
        QCOMPARE(r.updated, 1);
        QCOMPARE(r.added, 0);
    }

    void removedFilesAreDeleted()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        scanner.scan({{lib}});
        QVERIFY(QFile::remove(lib + "/pic.png"));
        const ScanResult r = scanner.scan({{lib}});
        QCOMPARE(r.removed, 1);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 2);
    }

    void hiddenFoldersSkipped()
    {
        const QString lib = freshLibrary();
        QDir().mkpath(lib + "/.privat");
        QFile::copy(dataDir + "/pic.png", lib + "/.privat/a.png");
        LibraryScanner scanner;
        scanner.scan({{lib}, true, {}});
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 3);
        const ScanResult r = scanner.scan({{lib}, false, {}});
        QCOMPARE(r.added, 1);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 4);
        // switching hiding back on removes it again
        QCOMPARE(scanner.scan({{lib}, true, {}}).removed, 1);
    }

    void excludedFoldersSkipped()
    {
        const QString lib = freshLibrary();
        QDir().mkpath(lib + "/skip");
        QFile::copy(dataDir + "/pic.png", lib + "/skip/a.png");
        LibraryScanner scanner;
        scanner.scan({{lib}, true, {lib + "/skip"}});
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 3);
    }

    void unreadableAndVanishingFiles()
    {
        const QString lib = freshLibrary();
        QVERIFY(QFile::setPermissions(lib + "/pic.png", QFileDevice::Permissions()));
        LibraryScanner scanner;
        const ScanResult r = scanner.scan({{lib}});
        QCOMPARE(r.failed, 1);
        QCOMPARE(r.added, 2);
        QFile::setPermissions(lib + "/pic.png", QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        // next run picks the file up
        QCOMPARE(scanner.scan({{lib}}).added, 1);
        // cancelled scans never delete
        std::atomic_bool cancel{true};
        QFile::remove(lib + "/pic.png");
        QCOMPARE(scanner.scan({{lib}}, &cancel).removed, 0);
    }

    void brokenFilesStillIndexed()
    {
        const QString lib = freshLibrary();
        QFile empty(lib + "/empty.jpg");
        QVERIFY(empty.open(QIODevice::WriteOnly));
        empty.close();
        LibraryScanner scanner;
        const ScanResult r = scanner.scan({{lib}});
        QCOMPARE(r.added, 4);
        QCOMPARE(r.failed, 0);
    }

    void overlappingRootsAndSymlinkLoop()
    {
        const QString lib = freshLibrary();
        QDir().mkpath(lib + "/sub");
        QFile::copy(dataDir + "/pic.png", lib + "/sub/s.png");
        QVERIFY(QFile::link(lib, lib + "/sub/loop"));
        LibraryScanner scanner;
        const ScanResult r = scanner.scan({{lib, lib + "/sub", lib + "/sub/loop"}});
        QCOMPARE(r.added, 4);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 4);
    }

    void unreadableDirectoryKeepsItsRows()
    {
        const QString lib = freshLibrary();
        QDir().mkpath(lib + "/sub");
        QFile::copy(dataDir + "/pic.png", lib + "/sub/s.png");
        LibraryScanner scanner;
        QCOMPARE(scanner.scan({{lib}}).added, 4);
        QVERIFY(QFile::setPermissions(lib + "/sub", QFileDevice::Permissions()));
        const ScanResult r = scanner.scan({{lib}});
        QFile::setPermissions(lib + "/sub", QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QCOMPARE(r.removed, 0);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 4);
    }

    void emptyRootLikeUnmountedKeepsRows()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        scanner.scan({{lib}});
        QVERIFY(QDir(lib).removeRecursively());
        QVERIFY(QDir().mkpath(lib)); // mount point without its content
        QCOMPARE(scanner.scan({{lib}}).removed, 0);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 3);
    }

    void rowsOfRemovedRootsArePurged()
    {
        const QString lib = freshLibrary();
        const QString other = work.filePath("otherroot");
        QDir().mkpath(other);
        QFile::copy(dataDir + "/pic.png", other + "/o.png");
        const QString otherCanon = QFileInfo(other).canonicalFilePath();
        LibraryScanner scanner;
        QCOMPARE(scanner.scan({{lib, otherCanon}}).added, 4);
        // a configured root that is currently missing keeps its rows
        QVERIFY(QDir(otherCanon).removeRecursively());
        scanner.scan({{lib, otherCanon}});
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 4);
        // dropping it from the settings removes them
        const ScanResult r = scanner.scan({{lib}});
        QCOMPARE(r.removed, 1);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 3);
    }

    void scanFolderOutsideRootsIsIgnored()
    {
        const QString lib = freshLibrary();
        const QString outside = work.filePath("outside");
        QDir().mkpath(outside);
        QFile::copy(dataDir + "/pic.png", outside + "/x.png");
        LibraryScanner scanner;
        scanner.scan({{lib}});
        QCOMPARE(scanner.scanFolder(outside, {{lib}}).added, 0);
        QCOMPARE(scanner.scanFolder(work.path(), {{lib}}).added, 0); // parent of the root
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 3);
        // a vanished root itself is not a reason to forget its files
        QVERIFY(QDir(lib).removeRecursively());
        QCOMPARE(scanner.scanFolder(lib, {{lib}}).removed, 0);
        QCOMPARE(MediaRepository().list(SortMode::Name, false).size(), 3);
    }

    void scanFolderIsDeltaForOneFolder()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        scanner.scan({{lib}});
        QDir().mkpath(lib + "/new");
        QFile::copy(dataDir + "/pic.png", lib + "/new/n.png");
        const ScanResult r = scanner.scanFolder(lib + "/new", {{lib}});
        QCOMPARE(r.added, 1);
    }

    // --- tags from XMP ---
    qint64 idOf(const QString &lib, const QString &name) { return MediaRepository().byFolderPrefix(lib).value(lib + "/" + name).id; }
    static QStringList manualNames(qint64 id)
    {
        QStringList out;
        for (const auto &t : TagRepository().tagsOf(id)) {
            if (t.source == TagSource::Manual) {
                out << t.name;
            }
        }
        out.sort();
        return out;
    }

    void tagsAreReadFromXmp()
    {
        const QString lib = freshLibrary();
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Urlaub", "Oma"}, "1"), XmpWriteResult::Ok);
        LibraryScanner().scan({{lib}});
        QCOMPARE(manualNames(idOf(lib, "photo.jpg")), (QStringList{"Oma", "Urlaub"}));
        QVERIFY(manualNames(idOf(lib, "pic.png")).isEmpty());
    }
    void fileIsTruthOnReindex()
    {
        const QString lib = freshLibrary();
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Urlaub", "Oma"}, "1"), XmpWriteResult::Ok);
        LibraryScanner scanner;
        scanner.scan({{lib}});
        const qint64 id = idOf(lib, "photo.jpg");
        TagRepository().replaceAuto(id, {{"Strand", {}, TagSource::Auto, 0.8, "1"}});
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Oma"}, "1"), XmpWriteResult::Ok);
        scanner.scan({{lib}});
        QCOMPARE(manualNames(id), QStringList{"Oma"});
        QCOMPARE(TagRepository().tagsOf(id).size(), 2); // Oma + the auto tag that only lives in the database
    }
    void pendingQueueProtectsManualTags()
    {
        const QString lib = freshLibrary();
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Urlaub", "Oma"}, "1"), XmpWriteResult::Ok);
        LibraryScanner scanner;
        scanner.scan({{lib}});
        const qint64 id = idOf(lib, "photo.jpg");
        QSqlQuery q(Database::connection());
        q.prepare("INSERT INTO write_queue(media_path, created_ms) VALUES (?, 0)");
        q.addBindValue(QString(lib + "/photo.jpg"));
        QVERIFY(q.exec());
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Fremd"}, "1"), XmpWriteResult::Ok);
        scanner.scan({{lib}});
        QCOMPARE(manualNames(id), (QStringList{"Oma", "Urlaub"}));
        QVERIFY(QSqlQuery(Database::connection()).exec("DELETE FROM write_queue"));
        // changed again after the queue drained: the file wins
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Fremd", "Zwei"}, "1"), XmpWriteResult::Ok);
        scanner.scan({{lib}});
        QCOMPARE(manualNames(id), (QStringList{"Fremd", "Zwei"}));
    }
    void tagsOnlyInTheDatabaseSurviveWhenFileWritingIsOff()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        ScanOptions options{{lib}};
        options.writeTagsToFiles = false;
        scanner.scan(options);
        const qint64 id = idOf(lib, "photo.jpg");
        TagRepository().addManual({id}, "Nur DB"); // never reaches the file: writing is off
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Extern"}, "1"), XmpWriteResult::Ok); // file changes elsewhere
        scanner.scan(options);
        QCOMPARE(manualNames(id), (QStringList{"Extern", "Nur DB"})); // file tags are added, DB tags kept
    }
    void readErrorDoesNotWipeTags()
    {
        const QString lib = freshLibrary();
        QCOMPARE(XmpTags::writeManual(lib + "/photo.jpg", {"Urlaub"}, "1"), XmpWriteResult::Ok);
        LibraryScanner scanner;
        scanner.scan({{lib}});
        const qint64 id = idOf(lib, "photo.jpg");
        QCOMPARE(manualNames(id), QStringList{"Urlaub"});
        // the file becomes unreadable for exiv2 (garbage, new size): reading fails, tags must stay
        QFile f(lib + "/photo.jpg");
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("garbage that is no image at all");
        f.close();
        scanner.scan({{lib}});
        QCOMPARE(manualNames(id), QStringList{"Urlaub"});
    }
    void galgalTagsWithConfidenceAreAuto()
    {
        const QString lib = freshLibrary();
        QFile f(QStringLiteral(SOURCE_DIR "/data/phone-xmp.xml"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        auto image = Exiv2::ImageFactory::open(QString(lib + "/photo.jpg").toStdString());
        image->readMetadata();
        QCOMPARE(Exiv2::XmpParser::decode(image->xmpData(), f.readAll().toStdString()), 0);
        image->writeMetadata();
        LibraryScanner().scan({{lib}});
        const qint64 id = idOf(lib, "photo.jpg");
        QCOMPARE(manualNames(id), QStringList{"Oma"});
        bool found = false;
        for (const auto &t : TagRepository().tagsOf(id)) {
            if (t.source == TagSource::Auto) {
                found = true;
                QCOMPARE(t.name, QString("Strand & Meer"));
                QVERIFY(t.confidence && qAbs(*t.confidence - 0.87) < 1e-6);
                QCOMPARE(t.appVersion, QString("1.4.0"));
            }
        }
        QVERIFY(found);
    }
    void faceNamesLandInPeople()
    {
        const QString lib = freshLibrary();
        XmpTags::read(lib + "/photo.jpg");
        auto image = Exiv2::ImageFactory::open(QString(lib + "/photo.jpg").toStdString());
        image->readMetadata();
        Exiv2::XmpData &x = image->xmpData();
        Exiv2::Value::UniquePtr bag = Exiv2::Value::create(Exiv2::xmpBag);
        x.add(Exiv2::XmpKey("Xmp.mwg-rs.Regions/mwg-rs:RegionList"), bag.get());
        x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Name"] = "Oma";
        x["Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Type"] = "Face";
        image->writeMetadata();
        LibraryScanner().scan({{lib}});
        QCOMPARE(TagRepository().peopleOf(idOf(lib, "photo.jpg")), QStringList{"Oma"});
    }
    void unchangedFileIsNotReread()
    {
        const QString lib = freshLibrary();
        LibraryScanner scanner;
        const int start = XmpTags::readCount();
        scanner.scan({{lib}});
        const int before = XmpTags::readCount();
        QCOMPARE(before - start, 2); // photo.jpg and pic.png, not the video
        scanner.scan({{lib}});
        QCOMPARE(XmpTags::readCount(), before);
    }
};

QTEST_GUILESS_MAIN(tst_Scanner)
#include "tst_scanner.moc"
