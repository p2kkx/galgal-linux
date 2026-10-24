#include <QTest>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <atomic>

#include "Database.h"
#include "LibraryScanner.h"
#include "MediaRepository.h"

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
};

QTEST_GUILESS_MAIN(tst_Scanner)
#include "tst_scanner.moc"
