#include <KLocalizedString>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "AlbumRepository.h"
#include "AlbumUploader.h"
#include "CollectionSync.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "FileTimes.h"
#include "MediaRepository.h"

class tst_AlbumUpload : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    static constexpr qint64 kMtime = 1577836800; // 2020-01-01

    // A picture that exists only on this computer
    qint64 localPicture(const QString &name, const QByteArray &content)
    {
        const QString path = work.filePath(name);
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(content);
        f.close();
        const timespec when{kMtime, 0};
        FileTimes::restore(path, {when, when});
        MediaRecord r;
        r.path = path;
        r.folder = work.path();
        r.name = name;
        r.size = content.size();
        r.mtimeMs = kMtime * 1000;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static WebDavClient client(const FakeNextcloud &nc) { return WebDavClient(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("u%1.db").arg(++counter)))); }

    void uploadCreatesFileWithMtimeAndLinksRow()
    {
        FakeNextcloud nc;
        auto dav = client(nc);
        AlbumRepository albums("pc");
        MediaRepository media;
        const qint64 id = localPicture("pic.jpg", "JPEGDATA");
        const qint64 album = albums.create("Urlaub");
        AlbumUploader up(dav, albums, media, "/galgal-uploads");
        QVERIFY(AlbumUploader::isLocalOnly(*media.get(id)));
        const auto r = up.add(album, {id}, AlbumUploader::Decision::Upload);
        QCOMPARE(r.uploaded, 1);
        QCOMPARE(r.failed, 0);
        QCOMPARE(nc.file("/galgal-uploads/Urlaub/pic.jpg"), QByteArray("JPEGDATA"));
        QCOMPARE(nc.mtimeOf("/galgal-uploads/Urlaub/pic.jpg").toSecsSinceEpoch(), kMtime);
        const MediaRecord row = *media.get(id);
        QCOMPARE(row.source, 2);
        QCOMPARE(row.remotePath, QString("/galgal-uploads/Urlaub/pic.jpg"));
        QVERIFY(!AlbumUploader::isLocalOnly(row));
        const auto items = albums.items(album);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].key, QString("/galgal-uploads/Urlaub/pic.jpg"));
        QVERIFY(items[0].localOnlyDevice.isEmpty());
        QCOMPARE(items[0].mediaId, id);
    }
    void localOnlyEntryHasDeviceAndNoPath()
    {
        FakeNextcloud nc;
        auto dav = client(nc);
        AlbumRepository albums("pc@home");
        MediaRepository media;
        const qint64 id = localPicture("mine.jpg", "abc");
        const qint64 album = albums.create("A");
        AlbumUploader up(dav, albums, media, "/galgal-uploads");
        nc.clearRequests();
        const auto r = up.add(album, {id}, AlbumUploader::Decision::LocalOnly);
        QCOMPARE(r.linkedLocalOnly, 1);
        QCOMPARE(nc.requestCount(), 0);
        const auto items = albums.items(album);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].localOnlyDevice, QString("pc@home"));
        QCOMPARE(items[0].key, QString("local:pc@home:mine.jpg|3"));
        QCOMPARE(media.get(id)->source, 0); // still a plain local picture
    }
    void collisionGetsSuffixAndSameFileIsReused()
    {
        FakeNextcloud nc;
        nc.putFile("/galgal-uploads/A/pic.jpg", "SOMETHING ELSE"); // other content, other size
        auto dav = client(nc);
        AlbumRepository albums("pc");
        MediaRepository media;
        const qint64 different = localPicture("pic.jpg", "DATA");
        const qint64 album = albums.create("A");
        AlbumUploader up(dav, albums, media, "/galgal-uploads");
        QCOMPARE(up.add(album, {different}, AlbumUploader::Decision::Upload).uploaded, 1);
        QCOMPARE(nc.file("/galgal-uploads/A/pic.jpg"), QByteArray("SOMETHING ELSE")); // never overwritten
        QCOMPARE(nc.file("/galgal-uploads/A/pic (2).jpg"), QByteArray("DATA"));
        QCOMPARE(media.get(different)->remotePath, QString("/galgal-uploads/A/pic (2).jpg"));
        // the same picture a second time (e.g. in another album with the same name): reused, no new copy
        const qint64 same = localPicture("pic2.jpg", "DATA");
        nc.putFile("/galgal-uploads/B/pic2.jpg", "DATA"); // already there from an earlier upload
        const qint64 albumB = albums.create("B");
        nc.clearRequests();
        const auto r = up.add(albumB, {same}, AlbumUploader::Decision::Upload);
        QCOMPARE(r.uploaded, 1);
        QCOMPARE(nc.requestCount("PUT"), 0);
        QCOMPARE(media.get(same)->remotePath, QString("/galgal-uploads/B/pic2.jpg"));
    }
    void offlineUploadFailsAndAddsNothing()
    {
        FakeNextcloud nc;
        auto dav = client(nc);
        AlbumRepository albums("pc");
        MediaRepository media;
        const qint64 id = localPicture("pic.jpg", "DATA");
        const qint64 album = albums.create("A");
        AlbumUploader up(dav, albums, media, "/galgal-uploads");
        nc.setOffline(true);
        const auto r = up.add(album, {id}, AlbumUploader::Decision::Upload);
        QCOMPARE(r.failed, 1);
        QCOMPARE(r.uploaded, 0);
        QVERIFY(!r.errors.isEmpty());
        QVERIFY(albums.items(album).isEmpty()); // not silently turned into a local-only entry
        QCOMPARE(media.get(id)->source, 0);
    }
    void cloudMediaIsAddedWithoutUpload()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/c.jpg", "x");
        auto dav = client(nc);
        AlbumRepository albums("pc");
        MediaRepository media;
        MediaRecord r;
        r.path = "nextcloud:/Fotos/c.jpg";
        r.folder = "nextcloud:/Fotos";
        r.name = "c.jpg";
        r.type = MediaType::Photo;
        const qint64 id = media.upsert(r);
        media.updateCloud(id, 1, "/Fotos/c.jpg", "e", 0);
        const qint64 album = albums.create("A");
        AlbumUploader up(dav, albums, media, "/galgal-uploads");
        nc.clearRequests();
        const auto res = up.add(album, {id}, AlbumUploader::Decision::Upload);
        QCOMPARE(res.uploaded, 0);
        QCOMPARE(nc.requestCount(), 0);
        QCOMPARE(albums.items(album)[0].key, QString("/Fotos/c.jpg"));
    }
    void serializedFileContainsNoLocalPath()
    {
        FakeNextcloud nc;
        auto dav = client(nc);
        AlbumRepository albums("pc");
        MediaRepository media;
        const qint64 up1 = localPicture("uploaded.jpg", "AAAA");
        const qint64 only = localPicture("only.jpg", "BB");
        const qint64 album = albums.create("Mixed");
        AlbumUploader up(dav, albums, media, "/galgal-uploads");
        up.add(album, {up1}, AlbumUploader::Decision::Upload);
        up.add(album, {only}, AlbumUploader::Decision::LocalOnly);
        CollectionSync sync(dav, albums, "/galgal-collections", "pc");
        QVERIFY(sync.syncAll().error.isEmpty());
        const QByteArray json = nc.file("/galgal-collections/Mixed.galgal.json");
        QVERIFY(!json.isEmpty());
        QVERIFY(!json.contains(work.path().toUtf8())); // the temp directory stands for the home folder
        QVERIFY(!json.contains("/home"));
        QVERIFY(json.contains("../galgal-uploads/Mixed/uploaded.jpg"));
        QVERIFY(json.contains("only.jpg"));
    }
};

QTEST_GUILESS_MAIN(tst_AlbumUpload)
#include "tst_albumupload.moc"
