#include <QSqlQuery>
#include <QTest>
#include <QTemporaryDir>
#include <atomic>
#include <thread>

#include "Database.h"
#include "MediaRepository.h"
#include "TagRepository.h"

static MediaRecord rec(const QString &path, qint64 smart)
{
    MediaRecord r;
    r.path = path;
    r.folder = QFileInfo(path).path();
    r.name = QFileInfo(path).fileName();
    r.smartMs = smart;
    r.mtimeMs = smart;
    r.type = MediaType::Photo;
    return r;
}

class tst_Database : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
private Q_SLOTS:
    void freshDbIsVersion3()
    {
        QVERIFY(Database::open(dir.filePath("a.db")));
        QCOMPARE(Database::schemaVersion(), 3);
    }
    void v1DbIsUpgradedAndKeepsData()
    {
        const QString p = dir.filePath("v1.db");
        QVERIFY(Database::open(p, 1));
        QCOMPARE(Database::schemaVersion(), 1);
        MediaRepository repo;
        MediaRecord r = rec("/x/a.jpg", 1);
        r.ctimeMs = 7;
        const qint64 id = repo.upsert(r);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 3);
        QVERIFY(repo.get(id).has_value());
        QCOMPARE(repo.get(id)->ctimeMs, 0); // forces one re-scan so existing XMP tags get imported
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT COUNT(*) FROM tags"));
        QVERIFY(q.exec("SELECT COUNT(*), MAX(generation) FROM write_queue"));
    }
    void reopenDoesNotMigrateAgain()
    {
        const QString p = dir.filePath("b.db");
        QVERIFY(Database::open(p));
        MediaRepository repo;
        repo.upsert(rec("/x/a.jpg", 1));
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 3);
        QCOMPARE(repo.list(SortMode::Smart, false).size(), 1);
    }
    void upsertSamePathUpdates()
    {
        QVERIFY(Database::open(dir.filePath("c.db")));
        MediaRepository repo;
        const qint64 id1 = repo.upsert(rec("/x/a.jpg", 1));
        const qint64 id2 = repo.upsert(rec("/x/a.jpg", 2));
        QCOMPARE(id1, id2);
        const auto all = repo.list(SortMode::Smart, false);
        QCOMPARE(all.size(), 1);
        QCOMPARE(all[0].smartMs, 2);
    }
    void smartSortsDescending()
    {
        QVERIFY(Database::open(dir.filePath("d.db")));
        MediaRepository repo;
        repo.upsert(rec("/x/a.jpg", 10));
        repo.upsert(rec("/x/b.jpg", 30));
        repo.upsert(rec("/x/c.jpg", 20));
        const auto all = repo.list(SortMode::Smart, false);
        QCOMPARE(all[0].name, QString("b.jpg"));
        QCOMPARE(all[1].name, QString("c.jpg"));
        QCOMPARE(all[2].name, QString("a.jpg"));
    }
    void nameSortIsCaseInsensitiveAscending()
    {
        QVERIFY(Database::open(dir.filePath("e.db")));
        MediaRepository repo;
        repo.upsert(rec("/x/C.jpg", 1));
        repo.upsert(rec("/x/b.jpg", 2));
        const auto all = repo.list(SortMode::Name, false);
        QCOMPARE(all[0].name, QString("b.jpg"));
        QCOMPARE(all[1].name, QString("C.jpg"));
    }
    void tagFilterManualAlwaysAutoByConfidence()
    {
        QVERIFY(Database::open(dir.filePath("h.db")));
        MediaRepository repo;
        TagRepository tags;
        const qint64 manual = repo.upsert(rec("/x/manual.jpg", 1));
        const qint64 strong = repo.upsert(rec("/x/strong.jpg", 2));
        const qint64 weak = repo.upsert(rec("/x/weak.jpg", 3));
        repo.upsert(rec("/x/none.jpg", 4));
        tags.addManual({manual}, "Strand");
        tags.replaceAuto(strong, {{"strand", {}, TagSource::Auto, 0.9, "1"}});
        tags.replaceAuto(weak, {{"Strand", {}, TagSource::Auto, 0.2, "1"}});
        MediaFilter f;
        f.tag = "STRAND";
        f.minConfidence = 0.5;
        QCOMPARE(repo.list(SortMode::Smart, f).size(), 2);
        f.minConfidence = 0;
        QCOMPARE(repo.list(SortMode::Smart, f).size(), 3);
        f.tag = "Gibtsnicht";
        QVERIFY(repo.list(SortMode::Smart, f).isEmpty());
        f.tag.clear();
        QCOMPARE(repo.list(SortMode::Smart, f).size(), 4);
    }
    void folderFilterIncludesSubfoldersButNotSiblings()
    {
        QVERIFY(Database::open(dir.filePath("i.db")));
        MediaRepository repo;
        repo.upsert(rec("/lib/a/1.jpg", 1));
        repo.upsert(rec("/lib/a/sub/2.jpg", 2));
        repo.upsert(rec("/lib/ab/3.jpg", 3));
        repo.upsert(rec("/lib/a_/4.jpg", 4));
        MediaFilter f;
        f.folder = "/lib/a";
        const auto list = repo.list(SortMode::Name, f);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].name, QString("1.jpg"));
        QCOMPARE(list[1].name, QString("2.jpg"));
    }
    void filtersCombine()
    {
        QVERIFY(Database::open(dir.filePath("j.db")));
        MediaRepository repo;
        TagRepository tags;
        const qint64 a = repo.upsert(rec("/lib/a/1.jpg", 1));
        const qint64 b = repo.upsert(rec("/lib/a/2.jpg", 2));
        const qint64 c = repo.upsert(rec("/lib/b/3.jpg", 3));
        for (qint64 id : {a, b, c}) {
            tags.addManual({id}, "Oma");
        }
        repo.setFavorite(a, true);
        repo.setFavorite(c, true);
        MediaFilter f;
        f.favoritesOnly = true;
        f.tag = "Oma";
        f.folder = "/lib/a";
        const auto list = repo.list(SortMode::Smart, f);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].id, a);
        QCOMPARE(repo.list(SortMode::Smart, true).size(), 2); // old signature still works
    }
    void connectionSurvivesThreadIdReuse()
    {
        QVERIFY(Database::open(dir.filePath("g.db")));
        MediaRepository repo;
        const qint64 id = repo.upsert(rec("/x/a.jpg", 1));
        std::atomic_int ok{0};
        for (int i = 0; i < 30; ++i) {
            // glibc hands the id of an exited thread to the next one
            std::thread t([&] { ok += MediaRepository().get(id).has_value() ? 1 : 0; });
            t.join();
        }
        QCOMPARE(ok.load(), 30);
    }
    void favoritesRemoveAndFolderPrefix()
    {
        QVERIFY(Database::open(dir.filePath("f.db")));
        MediaRepository repo;
        const qint64 id = repo.upsert(rec("/x/a.jpg", 1));
        repo.upsert(rec("/y/b.jpg", 2));
        repo.setFavorite(id, true);
        QCOMPARE(repo.list(SortMode::Smart, true).size(), 1);
        repo.updateOrientation(id, 6);
        QCOMPARE(repo.get(id)->orientation, 6);
        const auto inX = repo.byFolderPrefix("/x");
        QCOMPARE(inX.size(), 1);
        QVERIFY(inX.contains("/x/a.jpg"));
        repo.removeByPaths({"/x/a.jpg"});
        QVERIFY(!repo.get(id));
    }
};

QTEST_GUILESS_MAIN(tst_Database)
#include "tst_database.moc"
