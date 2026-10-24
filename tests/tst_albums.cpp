#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "AlbumRepository.h"
#include "Database.h"
#include "MediaRepository.h"

class tst_Albums : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    static qint64 addMedia(const QString &path, qint64 size = 100, int source = 0, const QString &remote = {}, qint64 smart = 1)
    {
        MediaRecord r;
        r.path = path;
        r.folder = QFileInfo(path).path();
        r.name = QFileInfo(path).fileName();
        r.size = size;
        r.smartMs = r.mtimeMs = smart;
        r.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(r);
        if (source != 0) {
            MediaRepository().updateCloud(id, source, remote, "e", 0);
        }
        return id;
    }
    static int scalar(const QString &sql)
    {
        QSqlQuery q(Database::connection());
        q.exec(sql);
        return q.next() ? q.value(0).toInt() : -1;
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("a%1.db").arg(++counter)))); }

    void createRenameDelete()
    {
        AlbumRepository repo("pc");
        const qint64 id = repo.create("Urlaub 2026");
        QVERIFY(id > 0);
        const auto albums = repo.albums();
        QCOMPARE(albums.size(), 1);
        QCOMPARE(albums[0].name, QString("Urlaub 2026"));
        const QString uuid = albums[0].uuid;
        QCOMPARE(uuid.size(), 36); // UUID without braces
        repo.rename(id, "Ferien");
        QCOMPARE(repo.albums()[0].name, QString("Ferien"));
        QCOMPARE(repo.albums()[0].uuid, uuid); // survives renaming
        QVERIFY(repo.albums()[0].modifiedMs >= repo.albums()[0].createdMs);
        QCOMPARE(repo.create("  "), qint64(0)); // no empty names
    }
    void addIsIdempotentAndClearsTombstone()
    {
        AlbumRepository repo("pc");
        const qint64 album = repo.create("A");
        const qint64 m = addMedia("/lib/a.jpg");
        repo.addMedia(album, {m});
        repo.addMedia(album, {m});
        QCOMPARE(repo.items(album).size(), 1);
        QCOMPARE(repo.mediaIds(album), QList<qint64>{m});
        repo.removeMedia(album, {m});
        QVERIFY(repo.items(album).isEmpty());
        QCOMPARE(scalar("SELECT COUNT(*) FROM album_removed"), 1);
        repo.addMedia(album, {m}); // added again: the tombstone goes
        QCOMPARE(scalar("SELECT COUNT(*) FROM album_removed"), 0);
        QCOMPARE(repo.items(album).size(), 1);
    }
    void keysFollowCloudPathOrLocalOnlyDevice()
    {
        AlbumRepository repo("pc@home");
        const qint64 album = repo.create("A");
        const qint64 cloud = addMedia("nextcloud:/Photos/a.jpg", 10, 1, "/Photos/a.jpg");
        const qint64 both = addMedia("/home/u/Nextcloud/Photos/b.jpg", 20, 2, "/Photos/b.jpg");
        const qint64 local = addMedia("/lib/c.jpg", 30);
        repo.addMedia(album, {cloud, both, local});
        QMap<QString, AlbumItemInfo> byKey;
        for (const auto &i : repo.items(album)) {
            byKey.insert(i.key, i);
        }
        QVERIFY(byKey.contains("/Photos/a.jpg"));
        QVERIFY(byKey.contains("/Photos/b.jpg"));
        QVERIFY(byKey["/Photos/b.jpg"].localOnlyDevice.isEmpty());
        QCOMPARE(byKey["/Photos/b.jpg"].mediaId, both);
        QCOMPARE(byKey.size(), 3);
        const auto localItem = byKey.value("local:pc@home:c.jpg|30");
        QCOMPARE(localItem.localOnlyDevice, QString("pc@home"));
        QCOMPARE(localItem.name, QString("c.jpg"));
        QCOMPARE(localItem.size, qint64(30));
    }
    void removeWritesTombstoneAndDirty()
    {
        AlbumRepository repo("pc");
        const qint64 album = repo.create("A");
        const qint64 m = addMedia("/lib/a.jpg");
        repo.addMedia(album, {m});
        QVERIFY(repo.dirtyAlbums().contains(album));
        repo.markClean(album, "etag1", "A.galgal.json");
        QVERIFY(repo.dirtyAlbums().isEmpty());
        repo.removeMedia(album, {m});
        QVERIFY(repo.dirtyAlbums().contains(album));
        QCOMPARE(scalar("SELECT COUNT(*) FROM album_removed"), 1);
    }
    void deleteLeavesGraveMarker()
    {
        AlbumRepository repo("pc");
        const qint64 album = repo.create("A");
        const qint64 m1 = addMedia("/lib/a.jpg");
        const qint64 m2 = addMedia("/lib/b.jpg");
        repo.addMedia(album, {m1, m2});
        const QList<qint64> members = repo.deleteAlbum(album);
        QCOMPARE(QSet<qint64>(members.begin(), members.end()), (QSet<qint64>{m1, m2}));
        QVERIFY(repo.albums().isEmpty()); // hidden …
        QCOMPARE(scalar("SELECT COUNT(*) FROM albums WHERE deleted_ms IS NOT NULL"), 1); // … but the grave stays for the sync
        QVERIFY(repo.dirtyAlbums().contains(album));
        QVERIFY(repo.get(album).has_value());
        QVERIFY(repo.get(album)->deleted);
        QVERIFY(repo.items(album).isEmpty());
        QCOMPARE(scalar("SELECT COUNT(*) FROM media"), 2); // pictures untouched
    }
    void unavailableItemsStayListed()
    {
        AlbumRepository repo("pc");
        const qint64 album = repo.create("A");
        const qint64 m = addMedia("nextcloud:/Photos/gone.jpg", 55, 1, "/Photos/gone.jpg");
        repo.addMedia(album, {m});
        MediaRepository().removeByPaths({"nextcloud:/Photos/gone.jpg"});
        const auto items = repo.items(album);
        QCOMPARE(items.size(), 1);
        QVERIFY(!items[0].available());
        QCOMPARE(items[0].name, QString("gone.jpg"));
        QCOMPARE(items[0].size, qint64(55));
        QVERIFY(repo.mediaIds(album).isEmpty());
        QCOMPARE(repo.albums()[0].itemCount, 1); // still counted
        // the picture comes back (new row): relinking by key makes it available again
        const qint64 back = addMedia("nextcloud:/Photos/gone.jpg", 55, 1, "/Photos/gone.jpg");
        repo.setItemMedia(album, "/Photos/gone.jpg", back);
        QCOMPARE(repo.mediaIds(album), QList<qint64>{back});
    }
    void lastUsedAlbumPersists()
    {
        AlbumRepository repo("pc");
        QCOMPARE(repo.lastUsedAlbum(), qint64(0));
        const qint64 a = repo.create("A");
        repo.setLastUsedAlbum(a);
        QCOMPARE(AlbumRepository("other").lastUsedAlbum(), a);
        repo.deleteAlbum(a);
        QCOMPARE(repo.lastUsedAlbum(), qint64(0)); // a deleted album is never preselected
    }
    void mediaInSeveralAlbumsAndOrderAndCover()
    {
        AlbumRepository repo("pc");
        const qint64 a = repo.create("A");
        const qint64 b = repo.create("B");
        const qint64 old = addMedia("/lib/old.jpg", 1, 0, {}, 10);
        const qint64 fresh = addMedia("/lib/new.jpg", 2, 0, {}, 20);
        repo.addMedia(a, {old, fresh});
        repo.addMedia(b, {fresh});
        QCOMPARE(repo.mediaIds(b), QList<qint64>{fresh});
        QCOMPARE(repo.mediaIds(a).size(), 2);
        const auto albums = repo.albums();
        QCOMPARE(albums[0].name, QString("A"));
        QCOMPARE(albums[0].itemCount, 2);
        QVERIFY(albums[0].coverMediaId > 0);
        QCOMPARE(repo.albumsOf(fresh).size(), 2);
    }
    void cascadeOnAlbumDelete()
    {
        AlbumRepository repo("pc");
        const qint64 a = repo.create("A");
        repo.addMedia(a, {addMedia("/lib/a.jpg")});
        repo.removeMedia(a, {addMedia("/lib/b.jpg")});
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("DELETE FROM albums"));
        QCOMPARE(scalar("SELECT COUNT(*) FROM album_items") + scalar("SELECT COUNT(*) FROM album_removed"), 0);
    }
};

QTEST_GUILESS_MAIN(tst_Albums)
#include "tst_albums.moc"
