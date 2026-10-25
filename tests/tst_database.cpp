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

// Row as an old schema version knows it (upsert would use columns that do not exist there yet)
static qint64 insertLegacy(const QString &path, qint64 ctime = 0)
{
    QSqlQuery q(Database::connection());
    q.prepare("INSERT INTO media(path, folder, name, ctime_ms, smart_ms, mtime_ms, media_type) VALUES (?, ?, ?, ?, 1, 1, 0)");
    q.addBindValue(path);
    q.addBindValue(QFileInfo(path).path());
    q.addBindValue(QFileInfo(path).fileName());
    q.addBindValue(ctime);
    return q.exec() ? q.lastInsertId().toLongLong() : 0;
}

class tst_Database : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
private Q_SLOTS:
    void freshDbIsVersion5()
    {
        QVERIFY(Database::open(dir.filePath("a.db")));
        QCOMPARE(Database::schemaVersion(), 10);
    }
    void v1DbIsUpgradedAndKeepsData()
    {
        const QString p = dir.filePath("v1.db");
        QVERIFY(Database::open(p, 1));
        QCOMPARE(Database::schemaVersion(), 1);
        MediaRepository repo;
        const qint64 id = insertLegacy("/x/a.jpg", 7);
        QVERIFY(id > 0);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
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
        QCOMPARE(Database::schemaVersion(), 10);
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
    void v3DbGetsCloudColumnsWithLocalDefaults()
    {
        const QString p = dir.filePath("v3.db");
        QVERIFY(Database::open(p, 3));
        MediaRepository repo;
        const qint64 id = insertLegacy("/x/a.jpg");
        QVERIFY(id > 0);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        const auto r = repo.get(id);
        QVERIFY(r.has_value());
        QCOMPARE(r->source, 0);
        QVERIFY(r->remotePath.isEmpty());
        QCOMPARE(r->missingListings, 0);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT path, ml_enabled, last_listed_ms FROM online_folders"));
    }
    void v9DbGetsExternalFlag()
    {
        const QString p = dir.filePath("v9.db");
        QVERIFY(Database::open(p, 9));
        QCOMPARE(Database::schemaVersion(), 9);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT external FROM media"));
    }
    void v8DbGetsBackupTables()
    {
        const QString p = dir.filePath("v8.db");
        QVERIFY(Database::open(p, 8));
        QCOMPARE(Database::schemaVersion(), 8);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT id, local_path, remote_path, include_sub, unmetered_only, skip_hidden, excluded_ext, last_sync_ms FROM backup_pairs"));
        QVERIFY(q.exec("SELECT pair_id, rel_path, mtime_ms, size, remote_path FROM backup_files"));
        QVERIFY(q.exec("SELECT hash, remote_path, uploaded_ms FROM backup_uploads"));
        QVERIFY(q.exec("SELECT id, ts_ms, pair_id, file, remote_path, ok, message FROM backup_log"));
    }
    void v7DbGetsHashColumns()
    {
        const QString p = dir.filePath("v7.db");
        QVERIFY(Database::open(p, 7));
        QCOMPARE(Database::schemaVersion(), 7);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT phash, phash_stamp FROM media"));
    }
    void v6DbGetsSearchIndex()
    {
        const QString p = dir.filePath("v6.db");
        QVERIFY(Database::open(p, 6));
        QCOMPARE(Database::schemaVersion(), 6);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT media_id, name, tags, people, ocr FROM search_fts WHERE search_fts MATCH 'x'"));
    }
    void v5DbGetsAnalysisTables()
    {
        const QString p = dir.filePath("v5.db");
        QVERIFY(Database::open(p, 5));
        QCOMPARE(Database::schemaVersion(), 5);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT id, name, thumbnail_face_id, created_ms, embedding, embedding_version FROM persons"));
        QVERIFY(q.exec("SELECT id, media_id, person_id, x, y, w, h, confidence, embedding, embedding_version FROM faces"));
        QVERIFY(q.exec("SELECT media_id, faces_ms, classify_ms, ocr_ms, gps_ms, mtime_ms FROM analysis_state"));
        QVERIFY(q.exec("SELECT media_id, text FROM media_ocr"));
        QVERIFY(q.exec("SELECT id, ts_ms, message, media_id FROM analysis_log"));
    }
    void v4DbGetsAlbumTables()
    {
        const QString p = dir.filePath("v4.db");
        QVERIFY(Database::open(p, 4));
        QCOMPARE(Database::schemaVersion(), 4);
        QVERIFY(Database::open(p));
        QCOMPARE(Database::schemaVersion(), 10);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT id, uuid, name, created_ms, modified_ms, etag, remote_file, deleted_ms, dirty FROM albums"));
        QVERIFY(q.exec("SELECT album_id, key, media_id, rel_path, name, size, taken_at, added_ms, local_only_device FROM album_items"));
        QVERIFY(q.exec("SELECT album_id, key, removed_ms FROM album_removed"));
        QVERIFY(q.exec("SELECT key, value FROM app_state"));
    }
    void cloudColumnsRoundTripAndLocalUpsertKeepsThem()
    {
        QVERIFY(Database::open(dir.filePath("c4.db")));
        MediaRepository repo;
        MediaRecord c = rec("nextcloud:/Fotos/a.jpg", 5);
        c.source = 1;
        c.remotePath = "/Fotos/a.jpg";
        c.remoteEtag = "abc";
        const qint64 id = repo.upsert(c);
        QCOMPARE(repo.get(id)->source, 1);
        QCOMPARE(repo.get(id)->remotePath, QString("/Fotos/a.jpg"));
        QCOMPARE(repo.get(id)->remoteEtag, QString("abc"));
        // a later scan-style upsert of the same path (source 0 in the record) must not reset the cloud bookkeeping
        MediaRecord again = rec("nextcloud:/Fotos/a.jpg", 6);
        repo.upsert(again);
        QCOMPARE(repo.get(id)->source, 1);
        QCOMPARE(repo.get(id)->remoteEtag, QString("abc"));
        repo.updateCloud(id, 2, "/Fotos/b.jpg", "def", 1);
        QCOMPARE(repo.get(id)->source, 2);
        QCOMPARE(repo.get(id)->remotePath, QString("/Fotos/b.jpg"));
        QCOMPARE(repo.get(id)->remoteEtag, QString("def"));
        QCOMPARE(repo.get(id)->missingListings, 1);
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
    void typeFilterShowsOnlyVideos()
    {
        QVERIFY(Database::open(dir.filePath("vt.db")));
        MediaRepository repo;
        MediaRecord photo = rec("/x/a.jpg", 1);
        MediaRecord video = rec("/x/b.mp4", 2);
        video.type = MediaType::Video;
        MediaRecord cloudVideo = rec("nextcloud:/V/c.mp4", 3);
        cloudVideo.type = MediaType::Video;
        repo.upsert(photo);
        repo.upsert(video);
        const qint64 cid = repo.upsert(cloudVideo);
        repo.updateCloud(cid, 1, "/V/c.mp4", "e", 0);
        MediaFilter f;
        QCOMPARE(repo.list(SortMode::Name, f).size(), 3);
        f.type = MediaType::Video;
        QCOMPARE(repo.list(SortMode::Name, f).size(), 2);
        f.type = MediaType::Photo;
        QCOMPARE(repo.list(SortMode::Name, f).size(), 1);
        f.type = MediaType::Video;
        f.favoritesOnly = true; // combines with the other filters
        QVERIFY(repo.list(SortMode::Name, f).isEmpty());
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
