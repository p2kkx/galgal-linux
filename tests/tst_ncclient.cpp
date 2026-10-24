#include <KLocalizedString>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "FakeNextcloud.h"
#include "LibraryScanner.h"
#include "MediaRepository.h"
#include "AlbumRepository.h"
#include "NextcloudClientConfig.h"
#include "OnlineFolderRepository.h"
#include "TagRepository.h"

class tst_NcClient : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    QString lib;
    ScanOptions options;
    // lib/Photos/a.jpg inside a sync folder (lib <-> "/"), lib2/b.jpg outside
    void setup()
    {
        QVERIFY(Database::open(work.filePath(QString("n%1.db").arg(++counter))));
        lib = work.filePath(QString("lib%1").arg(counter));
        QDir().mkpath(lib + "/Photos");
        QDir().mkpath(lib + "/../out" + QString::number(counter));
        QImage img(8, 8, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(lib + "/Photos/a.jpg"));
        QVERIFY(img.save(lib + "/../out" + QString::number(counter) + "/b.jpg"));
        lib = QFileInfo(lib).canonicalFilePath();
        options = ScanOptions{};
        options.roots = {lib, QFileInfo(lib + "/../out" + QString::number(counter)).canonicalFilePath()};
        options.syncFolders = {SyncFolder{lib, "/", "https://cloud.example.org", "alice"}};
    }
    static QList<MediaRecord> all()
    {
        return MediaRepository().list(SortMode::Name, false);
    }
    static MediaRecord byName(const QString &name)
    {
        for (const MediaRecord &r : all()) {
            if (r.name == name) {
                return r;
            }
        }
        return {};
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void parsesFixtureConfig()
    {
        const QList<SyncFolder> f = NextcloudClientConfig::read(QStringLiteral(SOURCE_DIR "/data/nextcloud.cfg"));
        QCOMPARE(f.size(), 3);
        auto find = [&](const QString &local) {
            for (const SyncFolder &s : f) {
                if (s.localPath == local) {
                    return s;
                }
            }
            return SyncFolder{};
        };
        const SyncFolder a = find("/home/u/Nextcloud");
        QCOMPARE(a.remotePath, QString("/"));
        QCOMPARE(a.server, QString("https://cloud.example.org"));
        QCOMPARE(a.loginName, QString("alice"));
        const SyncFolder b = find("/home/u/Fotos Sync");
        QCOMPARE(b.remotePath, QString("/Photos/2026"));
        const SyncFolder c = find("/data/nc x");
        QCOMPARE(c.remotePath, QString("/Ärger & 100%"));
        QCOMPARE(c.server, QString("https://h/nextcloud"));
        QCOMPARE(c.loginName, QString("bob"));
    }
    void syncFoldersAreFilteredByTheConnectedAccount()
    {
        const QList<SyncFolder> all = NextcloudClientConfig::read(QStringLiteral(SOURCE_DIR "/data/nextcloud.cfg"));
        QCOMPARE(NextcloudClientConfig::forAccount(all, "https://cloud.example.org", "alice").size(), 2);
        QCOMPARE(NextcloudClientConfig::forAccount(all, "https://cloud.example.org/", "alice").size(), 2); // slash does not matter
        QCOMPARE(NextcloudClientConfig::forAccount(all, "HTTPS://Cloud.Example.org", "alice").size(), 2);  // nor the case of the host
        QCOMPARE(NextcloudClientConfig::forAccount(all, "https://h/nextcloud", "bob").size(), 1);
        QVERIFY(NextcloudClientConfig::forAccount(all, "https://cloud.example.org", "bob").isEmpty());   // other user
        QVERIFY(NextcloudClientConfig::forAccount(all, "https://other.example.org", "alice").isEmpty()); // other server
        QVERIFY(NextcloudClientConfig::forAccount(all, "", "").isEmpty());                              // not connected
    }
    void mergedCloudRowTakesTheAlbumEntriesAlong()
    {
        setup();
        MediaRecord cloud;
        cloud.path = "nextcloud:/Photos/a.jpg";
        cloud.folder = "nextcloud:/Photos";
        cloud.name = "a.jpg";
        cloud.type = MediaType::Photo;
        const qint64 cloudId = MediaRepository().upsert(cloud);
        MediaRepository().updateCloud(cloudId, 1, "/Photos/a.jpg", "e1", 0);
        AlbumRepository albums("pc");
        const qint64 album = albums.create("A");
        albums.addMedia(album, {cloudId});
        LibraryScanner().scan(options); // the desktop client downloaded the picture: the rows merge
        const MediaRecord a = byName("a.jpg");
        QCOMPARE(a.source, 2);
        QCOMPARE(albums.mediaIds(album), QList<qint64>{a.id}); // still a member
        QVERIFY(albums.items(album)[0].available());
    }
    void missingOrBrokenConfigIsEmpty()
    {
        QVERIFY(NextcloudClientConfig::read(work.filePath("nope.cfg")).isEmpty());
        QFile f(work.filePath("broken.cfg"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("\x01\x02 not an ini [[[");
        f.close();
        QVERIFY(NextcloudClientConfig::read(work.filePath("broken.cfg")).isEmpty());
    }
    void remoteForMapsLocalPaths()
    {
        const QList<SyncFolder> folders{{"/home/u/Fotos Sync", "/Photos/2026", "s", "u"}, {"/home/u", "/", "s", "u"}};
        QCOMPARE(NextcloudClientConfig::remoteFor(folders, "/home/u/Fotos Sync/x/y.jpg"), QString("/Photos/2026/x/y.jpg")); // longest folder wins
        QCOMPARE(NextcloudClientConfig::remoteFor(folders, "/home/u/other.jpg"), QString("/other.jpg"));
        QVERIFY(NextcloudClientConfig::remoteFor(folders, "/home/uu/other.jpg").isEmpty());
        QVERIFY(NextcloudClientConfig::remoteFor(folders, "/elsewhere/a.jpg").isEmpty());
    }
    void localFileInSyncFolderBecomesLocalPlusCloud()
    {
        setup();
        // the cloud row exists first, with a favourite and a tag
        MediaRecord cloud;
        cloud.path = "nextcloud:/Photos/a.jpg";
        cloud.folder = "nextcloud:/Photos";
        cloud.name = "a.jpg";
        cloud.type = MediaType::Photo;
        cloud.source = 1;
        cloud.remotePath = "/Photos/a.jpg";
        cloud.remoteEtag = "e1";
        MediaRepository repo;
        const qint64 cloudId = repo.upsert(cloud);
        repo.updateCloud(cloudId, 1, "/Photos/a.jpg", "e1", 0);
        repo.setFavorite(cloudId, true);
        TagRepository().addManual({cloudId}, "Oma");
        LibraryScanner().scan(options);
        const auto rows = all();
        QCOMPARE(rows.size(), 2); // one merged row + the file outside
        const MediaRecord a = byName("a.jpg");
        QCOMPARE(a.source, 2);
        QCOMPARE(a.path, lib + "/Photos/a.jpg");
        QCOMPARE(a.remotePath, QString("/Photos/a.jpg"));
        QVERIFY(a.favorite);
        QCOMPARE(TagRepository().tagsOf(a.id).size(), 1);
        QVERIFY(!repo.get(cloudId).has_value());
        QCOMPARE(byName("b.jpg").source, 0);
    }
    void localFirstThenCloudListingDoesNotDuplicate()
    {
        setup();
        LibraryScanner().scan(options);
        QCOMPARE(byName("a.jpg").source, 2);
        FakeNextcloud nc;
        nc.putFile("/Photos/a.jpg", "same file on the server");
        nc.putFile("/Photos/only-cloud.jpg", "x");
        WebDavClient dav(NextcloudAccount{nc.url(), "alice"}, "secret", 3000);
        OnlineFolderRepository online;
        online.setSelected({"/Photos"});
        const auto r = online.refresh(dav, "/Photos", true);
        QCOMPARE(r.added, 1); // only the picture that is not synced to this computer
        QCOMPARE(all().size(), 3);
        QCOMPARE(byName("a.jpg").source, 2);
        QCOMPARE(byName("a.jpg").remoteEtag, nc.etagOf("/Photos/a.jpg"));
        QCOMPARE(byName("only-cloud.jpg").source, 1);
        // and a second listing keeps it that way
        QCOMPARE(online.refresh(dav, "/Photos", true).added, 0);
        QCOMPARE(all().size(), 3);
    }
    void unchangedKnownFileGetsLinkedWhenSyncFolderAppears()
    {
        setup();
        ScanOptions plain = options;
        plain.syncFolders.clear();
        LibraryScanner().scan(plain);
        QCOMPARE(byName("a.jpg").source, 0);
        LibraryScanner().scan(options); // the client was set up later; nothing on disk changed
        QCOMPARE(byName("a.jpg").source, 2);
    }
    void deletingLocalCopyKeepsCloudRow()
    {
        setup();
        LibraryScanner().scan(options);
        const qint64 id = byName("a.jpg").id;
        QVERIFY(QFile::remove(lib + "/Photos/a.jpg"));
        LibraryScanner().scan(options);
        const MediaRecord row = byName("a.jpg");
        QCOMPARE(row.id, id); // same row, favourites and tags stay
        QCOMPARE(row.source, 1);
        QCOMPARE(row.path, QString("nextcloud:/Photos/a.jpg"));
        QCOMPARE(row.folder, QString("nextcloud:/Photos"));
        QCOMPARE(row.remotePath, QString("/Photos/a.jpg"));
    }
    void cloudOnlyRowsSurviveALocalScan()
    {
        setup();
        MediaRecord cloud;
        cloud.path = "nextcloud:/Elsewhere/c.jpg";
        cloud.folder = "nextcloud:/Elsewhere";
        cloud.name = "c.jpg";
        cloud.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(cloud);
        MediaRepository().updateCloud(id, 1, "/Elsewhere/c.jpg", "e", 0);
        LibraryScanner().scan(options);
        QVERIFY(MediaRepository().get(id).has_value());
    }
    void fileOutsideSyncFolderStaysLocal()
    {
        setup();
        LibraryScanner().scan(options);
        QCOMPARE(byName("b.jpg").source, 0);
        QVERIFY(byName("b.jpg").remotePath.isEmpty());
    }
};

QTEST_GUILESS_MAIN(tst_NcClient)
#include "tst_ncclient.moc"
