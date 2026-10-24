#include <KLocalizedString>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "AlbumRepository.h"
#include "CollectionFile.h"
#include "CollectionSync.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"

namespace {
const QString kDir = "/galgal-collections";
}

class tst_CollectionSync : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    QString dbPath[2];

    // Two devices share one process: switching re-opens that device's database
    void useDevice(int n)
    {
        QVERIFY(Database::open(dbPath[n]));
    }
    static QString deviceName(int n) { return n == 0 ? "pc" : "phone"; }
    // A cloud row as the online folder listing would create it
    static qint64 cloudRow(const QString &remote, qint64 size = 100)
    {
        MediaRecord r;
        r.path = "nextcloud:" + remote;
        r.folder = "nextcloud:" + remote.left(remote.lastIndexOf('/'));
        r.name = remote.mid(remote.lastIndexOf('/') + 1);
        r.size = size;
        r.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(r);
        MediaRepository().updateCloud(id, 1, remote, "e1", 0);
        return id;
    }
    static CollectionSync::Result sync(FakeNextcloud &nc, int device, const QString &password = "secret")
    {
        WebDavClient dav(NextcloudAccount{nc.url(), "alice"}, password, 3000);
        AlbumRepository albums(device == 0 ? "pc" : "phone");
        CollectionSync s(dav, albums, kDir, device == 0 ? "pc" : "phone");
        return s.syncAll();
    }
    static QStringList remoteFiles(const FakeNextcloud &nc)
    {
        QStringList out;
        for (const QString &f : nc.files()) {
            if (f.startsWith(kDir + "/")) {
                out << f.mid(kDir.size() + 1);
            }
        }
        out.sort();
        return out;
    }
    static Collection readRemote(const FakeNextcloud &nc, const QString &file)
    {
        return *CollectionFile::fromJson(nc.file(kDir + "/" + file), nullptr);
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("galgal-linux");
        dbPath[0] = work.filePath("pc.db");
        dbPath[1] = work.filePath("phone.db");
    }
    void init()
    {
        QFile::remove(dbPath[0]);
        QFile::remove(dbPath[1]);
        useDevice(1);
        useDevice(0);
    }

    void newAlbumIsUploaded()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/2026/a.jpg", "x");
        useDevice(0);
        const qint64 m = cloudRow("/Fotos/2026/a.jpg");
        AlbumRepository albums("pc");
        const qint64 album = albums.create("Urlaub 2026");
        albums.addMedia(album, {m});
        const auto r = sync(nc, 0);
        QVERIFY(!r.offline);
        QVERIFY(r.error.isEmpty());
        QCOMPARE(r.pushed, 1);
        QCOMPARE(remoteFiles(nc), QStringList{"Urlaub 2026.galgal.json"});
        const Collection c = readRemote(nc, "Urlaub 2026.galgal.json");
        QCOMPARE(c.name, QString("Urlaub 2026"));
        QCOMPARE(c.id, albums.get(album)->uuid);
        QCOMPARE(c.items.size(), 1);
        QCOMPARE(c.items[0].path, QString("../Fotos/2026/a.jpg")); // relative to the collections folder
        QCOMPARE(c.items[0].name, QString("a.jpg"));
        QVERIFY(!nc.file(kDir + "/Urlaub 2026.galgal.json").contains("/home")); // no local paths
        QVERIFY(albums.dirtyAlbums().isEmpty());
        QCOMPARE(albums.get(album)->remoteFile, QString("Urlaub 2026.galgal.json"));
        QVERIFY(!albums.get(album)->etag.isEmpty());
        // a second sync does nothing
        nc.clearRequests();
        const auto again = sync(nc, 0);
        QCOMPARE(again.pushed, 0);
        QCOMPARE(nc.requestCount("PUT"), 0);
    }
    void remoteAlbumIsPulledAndResolved()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/2026/a.jpg", "x");
        useDevice(0);
        const qint64 m = cloudRow("/Fotos/2026/a.jpg");
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Reise");
        pc.addMedia(album, {m});
        sync(nc, 0);
        useDevice(1);
        const qint64 phoneRow = cloudRow("/Fotos/2026/a.jpg"); // the phone knows the same cloud picture
        const auto r = sync(nc, 1);
        QCOMPARE(r.pulled, 1);
        AlbumRepository phone("phone");
        QCOMPARE(phone.albums().size(), 1);
        QCOMPARE(phone.albums()[0].name, QString("Reise"));
        QCOMPARE(phone.mediaIds(phone.albums()[0].id), QList<qint64>{phoneRow});
        QVERIFY(phone.dirtyAlbums().isEmpty());
    }
    void twoDevicesEditingConcurrently()
    {
        FakeNextcloud nc;
        for (const char *p : {"/F/1.jpg", "/F/2.jpg", "/F/3.jpg", "/F/4.jpg"}) {
            nc.putFile(p, "x");
        }
        qint64 pcRows[4], phoneRows[4];
        const QStringList paths{"/F/1.jpg", "/F/2.jpg", "/F/3.jpg", "/F/4.jpg"};
        useDevice(0);
        for (int i = 0; i < 4; ++i) {
            pcRows[i] = cloudRow(paths[i]);
        }
        useDevice(1);
        for (int i = 0; i < 4; ++i) {
            phoneRows[i] = cloudRow(paths[i]);
        }
        useDevice(0);
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Shared");
        pc.addMedia(album, {pcRows[0], pcRows[1]});
        sync(nc, 0);
        useDevice(1);
        sync(nc, 1); // phone has the album now
        AlbumRepository phone("phone");
        const qint64 phoneAlbum = phone.albums()[0].id;
        // both change it while the other is "offline": pc adds 3 and removes 1, phone adds 4
        QTest::qWait(20);
        phone.addMedia(phoneAlbum, {phoneRows[3]});
        useDevice(0);
        pc.addMedia(album, {pcRows[2]});
        QTest::qWait(5);
        pc.removeMedia(album, {pcRows[0]});
        sync(nc, 0); // pc writes first
        useDevice(1);
        const auto r = sync(nc, 1); // phone's If-Match / etag is stale: merge, push
        QVERIFY(r.error.isEmpty());
        useDevice(0);
        sync(nc, 0); // the pc picks up what the phone merged
        QSet<QString> expected{"/F/2.jpg", "/F/3.jpg", "/F/4.jpg"};
        for (int device = 0; device < 2; ++device) {
            useDevice(device);
            AlbumRepository repo(device == 0 ? "pc" : "phone");
            QSet<QString> got;
            for (const auto &i : repo.items(repo.albums()[0].id)) {
                got.insert(i.key);
            }
            QCOMPARE(got, expected);
        }
        QCOMPARE(remoteFiles(nc), QStringList{"Shared.galgal.json"});
    }
    void renameKeepsIdAndReplacesFile()
    {
        FakeNextcloud nc;
        nc.putFile("/F/1.jpg", "x");
        useDevice(0);
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Old name");
        pc.addMedia(album, {cloudRow("/F/1.jpg")});
        sync(nc, 0);
        const QString id = readRemote(nc, "Old name.galgal.json").id;
        pc.rename(album, "New/name");
        sync(nc, 0);
        QCOMPARE(remoteFiles(nc), QStringList{"New_name.galgal.json"});
        QCOMPARE(readRemote(nc, "New_name.galgal.json").id, id);
        QCOMPARE(readRemote(nc, "New_name.galgal.json").name, QString("New/name"));
        QCOMPARE(pc.get(album)->remoteFile, QString("New_name.galgal.json"));
        // two albums with the same file name get distinct files
        const qint64 other = pc.create("New/name");
        pc.addMedia(other, {cloudRow("/F/1.jpg")});
        sync(nc, 0);
        QCOMPARE(remoteFiles(nc).size(), 2);
    }
    void deleteWritesGraveAndOtherDeviceFollows()
    {
        FakeNextcloud nc;
        nc.putFile("/F/1.jpg", "x");
        useDevice(0);
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Gone soon");
        pc.addMedia(album, {cloudRow("/F/1.jpg")});
        sync(nc, 0);
        useDevice(1);
        cloudRow("/F/1.jpg");
        sync(nc, 1);
        AlbumRepository phone("phone");
        QCOMPARE(phone.albums().size(), 1);
        useDevice(0);
        pc.deleteAlbum(album);
        sync(nc, 0);
        const Collection grave = readRemote(nc, "Gone soon.galgal.json");
        QVERIFY(grave.deleted);
        QVERIFY(!grave.deletedAt.isEmpty());
        QVERIFY(grave.items.isEmpty());
        useDevice(1);
        const auto r = sync(nc, 1);
        QCOMPARE(r.deleted, 1);
        QVERIFY(phone.albums().isEmpty());
        // the phone does not bring it back later
        sync(nc, 1);
        QVERIFY(phone.albums().isEmpty());
        QVERIFY(readRemote(nc, "Gone soon.galgal.json").deleted);
    }
    void offlineAlbumsStayDirtyAndSyncLater()
    {
        FakeNextcloud nc;
        nc.putFile("/F/1.jpg", "x");
        useDevice(0);
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Later");
        pc.addMedia(album, {cloudRow("/F/1.jpg")});
        nc.setOffline(true);
        const auto r = sync(nc, 0);
        QVERIFY(r.offline);
        QVERIFY(pc.dirtyAlbums().contains(album));
        QCOMPARE(pc.albums().size(), 1); // nothing lost locally
        nc.setOffline(false);
        const auto ok = sync(nc, 0);
        QVERIFY(!ok.offline);
        QCOMPARE(remoteFiles(nc), QStringList{"Later.galgal.json"});
        QVERIFY(pc.dirtyAlbums().isEmpty());
    }
    void unauthorizedIsReportedNotThrown()
    {
        FakeNextcloud nc;
        useDevice(0);
        AlbumRepository pc("pc");
        pc.create("A");
        const auto r = sync(nc, 0, "wrong");
        QVERIFY(!r.error.isEmpty());
        QVERIFY(r.unauthorized);
        QVERIFY(!r.offline);
        QCOMPARE(pc.dirtyAlbums().size(), 1);
    }
    void unresolvableItemsSurviveAndAreHealedWhenUnique()
    {
        FakeNextcloud nc;
        // another device wrote an album with two entries this device cannot place: one moved, one unknown
        Collection c;
        c.id = "11111111-2222-3333-4444-555555555555";
        c.name = "Foreign";
        c.createdAt = c.modifiedAt = "2026-10-01T00:00:00.000Z";
        c.modifiedBy = "phone";
        CollectionItem moved;
        moved.path = "../Old/place/m.jpg";
        moved.name = "m.jpg";
        moved.size = 100;
        moved.addedAt = "2026-10-01T00:00:00.000Z";
        CollectionItem unknown;
        unknown.path = "../Nowhere/u.jpg";
        unknown.name = "u.jpg";
        unknown.size = 7;
        unknown.addedAt = "2026-10-01T00:00:01.000Z";
        c.items << moved << unknown;
        nc.putFile(kDir + "/Foreign.galgal.json", CollectionFile::toJson(c));
        useDevice(0);
        const qint64 newRow = cloudRow("/New/place/m.jpg", 100); // same name + size, unique
        AlbumRepository pc("pc");
        const auto r = sync(nc, 0);
        QVERIFY(r.error.isEmpty());
        const Album album = pc.albums()[0];
        const auto items = pc.items(album.id);
        QCOMPARE(items.size(), 2); // nothing dropped
        int available = 0;
        for (const auto &i : items) {
            available += i.available();
            if (i.name == "m.jpg") {
                QCOMPARE(i.mediaId, newRow);
                QCOMPARE(i.key, QString("/New/place/m.jpg")); // healed key
            }
            if (i.name == "u.jpg") {
                QVERIFY(!i.available());
            }
        }
        QCOMPARE(available, 1);
        // the healed path goes back into the file, the unresolvable entry stays untouched
        const Collection written = readRemote(nc, "Foreign.galgal.json");
        QCOMPARE(written.items.size(), 2);
        QStringList paths;
        for (const auto &i : written.items) {
            paths << i.path;
        }
        paths.sort();
        QCOMPARE(paths, (QStringList{"../New/place/m.jpg", "../Nowhere/u.jpg"}));
    }
    void albumEntriesAreRelinkedWhenRowsAppearLater()
    {
        FakeNextcloud nc;
        nc.putFile("/F/1.jpg", "x");
        useDevice(0);
        const qint64 row = cloudRow("/F/1.jpg");
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Reise");
        pc.addMedia(album, {row});
        sync(nc, 0);
        useDevice(1); // a fresh device: the album comes before the online folder listing
        sync(nc, 1);
        AlbumRepository phone("phone");
        const qint64 phoneAlbum = phone.albums()[0].id;
        QVERIFY(phone.mediaIds(phoneAlbum).isEmpty()); // not known yet: "not available"
        QCOMPARE(phone.items(phoneAlbum).size(), 1);
        const qint64 phoneRow = cloudRow("/F/1.jpg"); // the listing arrives
        sync(nc, 1);                                     // nothing changed on the server
        QCOMPARE(phone.mediaIds(phoneAlbum), QList<qint64>{phoneRow});
        // the picture disappears and comes back as a new row (two listings missed, then it is there again)
        MediaRepository().removeByPaths({"nextcloud:/F/1.jpg"});
        QVERIFY(phone.mediaIds(phoneAlbum).isEmpty());
        const qint64 again = cloudRow("/F/1.jpg");
        sync(nc, 1);
        QCOMPARE(phone.mediaIds(phoneAlbum), QList<qint64>{again});
    }
    void healingWritesATombstoneAndDoesNotPingPong()
    {
        FakeNextcloud nc;
        nc.putFile("/Bilder/a.jpg", "x"); // the picture moved from /Fotos to /Bilder; /Fotos/a.jpg is gone
        // an album that still names the old path
        Collection c;
        c.id = "22222222-2222-2222-2222-222222222222";
        c.name = "Moved";
        c.createdAt = c.modifiedAt = "2026-10-01T00:00:00.000Z";
        c.modifiedBy = "phone";
        CollectionItem it;
        it.path = "../Fotos/a.jpg";
        it.name = "a.jpg";
        it.size = 1;
        it.addedAt = "2026-10-01T00:00:00.000Z";
        c.items << it;
        nc.putFile(kDir + "/Moved.galgal.json", CollectionFile::toJson(c));
        // pc knows /Bilder, the phone still has the old row and cannot heal
        useDevice(0);
        cloudRow("/Bilder/a.jpg", 1);
        useDevice(1);
        cloudRow("/Fotos/a.jpg", 1);
        int puts = 0;
        for (int round = 0; round < 4; ++round) {
            for (int device : {0, 1}) {
                useDevice(device);
                nc.clearRequests();
                sync(nc, device);
                puts += nc.requestCount("PUT");
            }
        }
        // after the first healing round trip nothing is written any more
        QVERIFY2(puts <= 3, qPrintable(QString("PUT count: %1").arg(puts)));
        nc.clearRequests();
        for (int device : {0, 1}) {
            useDevice(device);
            sync(nc, device);
        }
        QCOMPARE(nc.requestCount("PUT"), 0);
        // the file names the new path and carries a tombstone for the old one
        const Collection written = readRemote(nc, "Moved.galgal.json");
        QStringList paths;
        for (const auto &i : written.items) {
            paths << i.path;
        }
        QVERIFY(paths.contains("../Bilder/a.jpg"));
        QVERIFY(!paths.contains("../Fotos/a.jpg"));
    }
    void healingOnlyWhenTheOldPathIsGoneOnTheServer()
    {
        FakeNextcloud nc;
        nc.putFile("/Alt/a.jpg", "x"); // the old path is still valid …
        nc.putFile("/Neu/a.jpg", "x"); // … and the same name + size exists elsewhere
        Collection c;
        c.id = "33333333-3333-3333-3333-333333333333";
        c.name = "Keep";
        c.createdAt = c.modifiedAt = "2026-10-01T00:00:00.000Z";
        c.modifiedBy = "phone";
        CollectionItem it;
        it.path = "../Alt/a.jpg";
        it.name = "a.jpg";
        it.size = 1;
        it.addedAt = "2026-10-01T00:00:00.000Z";
        c.items << it;
        nc.putFile(kDir + "/Keep.galgal.json", CollectionFile::toJson(c));
        useDevice(0);
        cloudRow("/Neu/a.jpg", 1); // this device only knows the other copy
        sync(nc, 0);
        AlbumRepository pc("pc");
        const auto items = pc.items(pc.albums()[0].id);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].key, QString("/Alt/a.jpg")); // not rewritten: it is valid for everybody else
        QCOMPARE(readRemote(nc, "Keep.galgal.json").items[0].path, QString("../Alt/a.jpg"));
    }
    void lostDeleteAfterRenameDoesNotFlipFlop()
    {
        FakeNextcloud nc;
        nc.putFile("/F/1.jpg", "x");
        useDevice(0);
        AlbumRepository pc("pc");
        const qint64 album = pc.create("Old name");
        pc.addMedia(album, {cloudRow("/F/1.jpg")});
        sync(nc, 0);
        const QByteArray oldFile = nc.file(kDir + "/Old name.galgal.json");
        pc.rename(album, "New name");
        sync(nc, 0);
        QCOMPARE(remoteFiles(nc), QStringList{"New name.galgal.json"});
        // the removal of the old file got lost (e.g. the network dropped): it is back on the server
        nc.putFile(kDir + "/Old name.galgal.json", oldFile);
        QStringList names;
        for (int i = 0; i < 4; ++i) {
            sync(nc, 0);
            names << pc.get(album)->remoteFile;
        }
        QCOMPARE(remoteFiles(nc), QStringList{"New name.galgal.json"}); // the stale copy is cleaned up
        QCOMPARE(QSet<QString>(names.begin(), names.end()).size(), 1);  // and the album does not hop between file names
        QCOMPARE(names[0], QString("New name.galgal.json"));
    }
    void timestampsInTheFileEndWithZ()
    {
        FakeNextcloud nc;
        useDevice(0);
        AlbumRepository pc("pc");
        pc.addMedia(pc.create("Z"), {});
        sync(nc, 0);
        const QByteArray json = nc.file(kDir + "/Z.galgal.json");
        const QJsonObject o = QJsonDocument::fromJson(json).object();
        for (const char *key : {"createdAt", "modifiedAt"}) {
            const QString v = o[key].toString();
            QVERIFY2(v.endsWith("Z") && v.contains('T'), qPrintable(v));
            QVERIFY2(!v.contains("+00:00"), qPrintable(v));
        }
    }
    void sameIdTwoFilesNewestWins()
    {
        FakeNextcloud nc;
        Collection older;
        older.id = "dup-id";
        older.name = "Old copy";
        older.createdAt = older.modifiedAt = "2026-10-01T00:00:00.000Z";
        older.modifiedBy = "a";
        Collection newer = older;
        newer.name = "New copy";
        newer.modifiedAt = "2026-10-05T00:00:00.000Z";
        nc.putFile(kDir + "/Old copy.galgal.json", CollectionFile::toJson(older));
        nc.putFile(kDir + "/New copy.galgal.json", CollectionFile::toJson(newer));
        useDevice(0);
        AlbumRepository pc("pc");
        const auto r = sync(nc, 0);
        QVERIFY(r.error.isEmpty());
        QCOMPARE(pc.albums().size(), 1);
        QCOMPARE(pc.albums()[0].name, QString("New copy"));
        QCOMPARE(remoteFiles(nc), QStringList{"New copy.galgal.json"}); // the older duplicate is removed
    }
    void oldGravesAreCleanedUp()
    {
        FakeNextcloud nc;
        Collection grave;
        grave.id = "old-grave";
        grave.deleted = true;
        grave.deletedAt = QDateTime::currentDateTimeUtc().addDays(-100).toString(Qt::ISODateWithMs);
        Collection fresh;
        fresh.id = "fresh-grave";
        fresh.deleted = true;
        fresh.deletedAt = QDateTime::currentDateTimeUtc().addDays(-10).toString(Qt::ISODateWithMs);
        nc.putFile(kDir + "/Old.galgal.json", CollectionFile::toJson(grave));
        nc.putFile(kDir + "/Fresh.galgal.json", CollectionFile::toJson(fresh));
        useDevice(0);
        sync(nc, 0);
        QCOMPARE(remoteFiles(nc), QStringList{"Fresh.galgal.json"});
    }
    void foreignFilesInTheFolderAreIgnored()
    {
        FakeNextcloud nc;
        nc.putFile(kDir + "/notes.txt", "hello");
        nc.putFile(kDir + "/broken.galgal.json", "{ this is not json");
        useDevice(0);
        AlbumRepository pc("pc");
        pc.create("Mine");
        const auto r = sync(nc, 0);
        QVERIFY(r.error.isEmpty());
        QVERIFY(nc.exists(kDir + "/notes.txt"));
        QCOMPARE(nc.file(kDir + "/broken.galgal.json"), QByteArray("{ this is not json")); // never overwritten
        QVERIFY(nc.exists(kDir + "/Mine.galgal.json"));
    }
};

QTEST_GUILESS_MAIN(tst_CollectionSync)
#include "tst_collectionsync.moc"
