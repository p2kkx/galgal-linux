#include <QTest>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QSqlQuery>

#include "Database.h"
#include "MediaRepository.h"
#include "TrashService.h"

// Files and the trash live below the build directory: KIO only uses $XDG_DATA_HOME/Trash for files on the
// same device as that directory, so /tmp would end up in a per-mount trash instead.
class tst_Trash : public QObject
{
    Q_OBJECT
    QTemporaryDir work{QDir::currentPath() + QStringLiteral("/trashtest-XXXXXX")};
    QString lib;
    TrashService *service = nullptr;
    int counter = 0;

    qint64 indexedFile(const QString &name, const QString &dir = QString())
    {
        const QString d = dir.isEmpty() ? lib : dir;
        QFile f(d + "/" + name);
        Q_ASSERT(f.open(QIODevice::WriteOnly));
        f.write("data");
        f.close();
        MediaRecord r;
        r.path = f.fileName();
        r.folder = d;
        r.name = name;
        r.size = 4;
        return MediaRepository().upsert(r);
    }
    static int trashRows()
    {
        QSqlQuery q(Database::connection());
        q.exec(QStringLiteral("SELECT COUNT(*) FROM trash_records"));
        q.next();
        return q.value(0).toInt();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(work.isValid());
        qputenv("XDG_DATA_HOME", work.filePath("xdg").toUtf8());
        QDir().mkpath(work.filePath("xdg"));
    }
    void init()
    {
        lib = work.filePath(QStringLiteral("lib%1").arg(++counter));
        QDir().mkpath(lib);
        Database::open(work.filePath(QStringLiteral("db%1.db").arg(counter)));
        delete service;
        service = new TrashService(work.filePath("thumbs"));
        service->setScanOptions({{lib}, true, {}});
    }
    void cleanupTestCase() { delete service; }

    void trashAndRestoreRoundTrip()
    {
        const qint64 id = indexedFile("a.jpg");
        QSignalSpy done(service, &TrashService::finished);
        service->trash({id});
        QVERIFY(done.wait(15000));
        QCOMPARE(done.last().at(0).toInt(), 1);
        QVERIFY(!QFile::exists(lib + "/a.jpg"));
        QCOMPARE(trashRows(), 1);
        QVERIFY(!MediaRepository().get(id));

        const auto recs = service->records();
        QCOMPARE(recs.size(), 1);
        QCOMPARE(recs[0].originalPath, lib + "/a.jpg");
        QVERIFY2(!TrashService::trashedFilePath(recs[0].trashUrl).isEmpty(), qPrintable(recs[0].trashUrl));

        service->restore({recs[0].id});
        QVERIFY(done.wait(15000));
        QVERIFY(QFile::exists(lib + "/a.jpg"));
        QCOMPARE(trashRows(), 0);
        QCOMPARE(MediaRepository().byFolderPrefix(lib).size(), 1); // restored file is indexed again
    }

    void deletePermanentlyRemovesFromTrash()
    {
        const qint64 id = indexedFile("b.jpg");
        QSignalSpy done(service, &TrashService::finished);
        service->trash({id});
        QVERIFY(done.wait(15000));
        const auto rec = service->records().first();
        const QString trashed = TrashService::trashedFilePath(rec.trashUrl);
        QVERIFY(QFile::exists(trashed));
        service->deletePermanently({rec.id});
        QVERIFY(done.wait(15000));
        QVERIFY(!QFile::exists(trashed));
        QCOMPARE(trashRows(), 0);
    }

    void externallyEmptiedTrashIsReconciled()
    {
        const qint64 id = indexedFile("c.jpg");
        QSignalSpy done(service, &TrashService::finished);
        service->trash({id});
        QVERIFY(done.wait(15000));
        const auto rec = service->records().first();
        // what a file manager's "empty trash" does
        QVERIFY(QFile::remove(TrashService::trashedFilePath(rec.trashUrl)));
        const QString info = work.filePath("xdg/Trash/info/c.jpg.trashinfo");
        QVERIFY(QFile::remove(info));
        QSignalSpy rec2(service, &TrashService::reconciled);
        service->reconcile();
        QVERIFY(rec2.wait(15000));
        QCOMPARE(trashRows(), 0);
    }

    void foreignEntryWithReusedNameSurvives()
    {
        const qint64 a = indexedFile("foo.jpg");
        QSignalSpy done(service, &TrashService::finished);
        service->trash({a});
        QVERIFY(done.wait(15000));
        const auto recA = service->records().first();
        // the user restores it in a file manager; the entry disappears ...
        QVERIFY(QFile::remove(TrashService::trashedFilePath(recA.trashUrl)));
        QVERIFY(QFile::remove(work.filePath("xdg/Trash/info/foo.jpg.trashinfo")));
        // ... and later trashes a different file of the same name there (not ours)
        QDir().mkpath(lib + "/sub");
        const qint64 b = indexedFile("foo.jpg", lib + "/sub");
        service->trash({b});
        QVERIFY(done.wait(15000));
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec(QStringLiteral("DELETE FROM trash_records WHERE original_path LIKE '%/sub/foo.jpg'")));
        const QString foreign = work.filePath("xdg/Trash/files/foo.jpg");
        QVERIFY(QFile::exists(foreign));

        QSignalSpy rec(service, &TrashService::reconciled);
        service->reconcile();
        QVERIFY(rec.wait(15000));
        QCOMPARE(trashRows(), 0); // our stale record is gone
        service->emptyAll();
        QTest::qWait(300);
        QVERIFY(QFile::exists(foreign)); // the foreign file was not touched
    }

    void emptyAllOnlyTouchesOwnRecords()
    {
        const qint64 a = indexedFile("d1.jpg");
        const qint64 b = indexedFile("d2.jpg");
        QSignalSpy done(service, &TrashService::finished);
        service->trash({a, b});
        QVERIFY(done.wait(15000));
        QCOMPARE(trashRows(), 2);
        service->emptyAll();
        QVERIFY(done.wait(15000));
        QCOMPARE(trashRows(), 0);
    }
};

QTEST_GUILESS_MAIN(tst_Trash)
#include "tst_trash.moc"
