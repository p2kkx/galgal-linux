#include <KLocalizedString>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "AlbumController.h"
#include "AlbumRepository.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "MemoryCredentialStore.h"
#include "NextcloudController.h"

class tst_AlbumController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    qint64 localPicture(const QString &name)
    {
        const QString path = work.filePath(name);
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write("DATA");
        MediaRecord r;
        r.path = path;
        r.folder = work.path();
        r.name = name;
        r.size = 4;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static qint64 cloudPicture(const QString &remote)
    {
        MediaRecord r;
        r.path = "nextcloud:" + remote;
        r.folder = "nextcloud:" + remote.left(remote.lastIndexOf('/'));
        r.name = remote.mid(remote.lastIndexOf('/') + 1);
        r.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(r);
        MediaRepository().updateCloud(id, 1, remote, "e", 0);
        return id;
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("ac%1.db").arg(++counter)))); }

    void addToAlbumAsksForLocalOnly()
    {
        AlbumController c(nullptr);
        const qint64 album = c.createAlbum("A");
        QVERIFY(album > 0);
        const qint64 local = localPicture("l.jpg");
        const qint64 cloud = cloudPicture("/F/c.jpg");
        QSignalSpy ask(&c, &AlbumController::localOnlyDecisionNeeded);
        c.addToAlbum(album, {cloud});
        QCOMPARE(ask.size(), 0);
        QCOMPARE(AlbumRepository().mediaIds(album), QList<qint64>{cloud});
        c.addToAlbum(album, {local, cloud});
        QCOMPARE(ask.size(), 1);
        QCOMPARE(ask[0][0].toLongLong(), album);
        QCOMPARE(ask[0][1].value<QList<qint64>>(), QList<qint64>{local}); // only the one that is local-only
        QCOMPARE(AlbumRepository().mediaIds(album).size(), 1); // nothing added before the user decided
        c.decideLocalOnly(album, {local}, false);
        QCOMPARE(AlbumRepository().mediaIds(album).size(), 2);
        QCOMPARE(AlbumRepository().items(album).last().localOnlyDevice.isEmpty(), false);
    }
    void lastUsedAlbumIsPreselected()
    {
        AlbumController c(nullptr);
        QCOMPARE(c.lastUsedAlbum(), qint64(0));
        const qint64 a = c.createAlbum("A");
        const qint64 b = c.createAlbum("B");
        c.addToAlbum(a, {cloudPicture("/F/1.jpg")});
        QCOMPARE(c.lastUsedAlbum(), a);
        c.addToAlbum(b, {cloudPicture("/F/2.jpg")});
        QCOMPARE(c.lastUsedAlbum(), b);
        QCOMPARE(c.createAlbum("  "), qint64(0)); // no empty names
        QCOMPARE(c.albumModelNames(), (QStringList{"A", "B"}));
    }
    void deleteAlbumAlsoFilesGoesThroughTheNormalDialogs()
    {
        AlbumController c(nullptr);
        const qint64 album = c.createAlbum("A");
        const qint64 m1 = cloudPicture("/F/1.jpg");
        const qint64 m2 = localPicture("2.jpg");
        AlbumRepository().addMedia(album, {m1, m2});
        QSignalSpy files(&c, &AlbumController::deleteFilesRequested);
        c.deleteAlbum(album, true);
        QCOMPARE(files.size(), 1);
        const auto ids = files[0][0].value<QList<qint64>>();
        QCOMPARE(QSet<qint64>(ids.begin(), ids.end()), (QSet<qint64>{m1, m2}));
        QVERIFY(AlbumRepository().albums().isEmpty());
        QVERIFY(MediaRepository().get(m1).has_value()); // the controller itself never deletes pictures
        const qint64 other = c.createAlbum("B");
        AlbumRepository().addMedia(other, {m1});
        c.deleteAlbum(other, false);
        QCOMPARE(files.size(), 1); // album only: no file dialog
    }
    void unavailableEntriesAreCountedAndNamed()
    {
        AlbumController c(nullptr);
        const qint64 album = c.createAlbum("A");
        const qint64 m = cloudPicture("/F/gone.jpg");
        AlbumRepository().addMedia(album, {m});
        MediaRepository().removeByPaths({"nextcloud:/F/gone.jpg"});
        QCOMPARE(c.unavailableCount(album), 1);
        QCOMPARE(c.unavailableNames(album), QStringList{"gone.jpg"});
    }
    void syncRunsAfterChangeAndReportsOffline()
    {
        FakeNextcloud nc;
        MemoryCredentialStore *store = new MemoryCredentialStore;
        NextcloudController nextcloud(std::unique_ptr<CredentialStore>(store), work.filePath("cache"), work.filePath("data"));
        nextcloud.setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        AlbumController c(&nextcloud);
        c.setSyncDelayMs(10);
        c.setCollectionsFolder("galgal-collections");
        QSignalSpy done(&c, &AlbumController::syncFinished);
        const qint64 album = c.createAlbum("Synced");
        c.addToAlbum(album, {cloudPicture("/Fotos/a.jpg")});
        QTRY_VERIFY_WITH_TIMEOUT(done.size() >= 1, 8000);
        QTRY_VERIFY_WITH_TIMEOUT(nc.exists("/galgal-collections/Synced.galgal.json"), 8000);
        QCOMPARE(c.syncState(), int(AlbumController::SyncIdle));
        // offline: the album stays dirty and the state says so
        nc.setOffline(true);
        const int before = done.size();
        c.renameAlbum(album, "Renamed");
        QTRY_VERIFY_WITH_TIMEOUT(done.size() > before, 8000);
        QCOMPARE(c.syncState(), int(AlbumController::SyncOffline));
        QCOMPARE(AlbumRepository().albums()[0].name, QString("Renamed"));
        QVERIFY(!AlbumRepository().dirtyAlbums().isEmpty());
        nc.setOffline(false);
        c.syncNow();
        QTRY_VERIFY_WITH_TIMEOUT(nc.exists("/galgal-collections/Renamed.galgal.json"), 8000);
        QTRY_COMPARE_WITH_TIMEOUT(c.syncState(), int(AlbumController::SyncIdle), 8000);
    }
    void exportRunsInBackgroundAndReports()
    {
        AlbumController c(nullptr);
        const qint64 album = c.createAlbum("Export me");
        AlbumRepository().addMedia(album, {localPicture("e1.jpg"), localPicture("e2.jpg")});
        QSignalSpy done(&c, &AlbumController::exportFinished);
        QSignalSpy progress(&c, &AlbumController::exportProgress);
        c.exportToFolder(album, work.filePath("exports"));
        QVERIFY(c.exporting());
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 8000);
        QVERIFY(!c.exporting());
        QVERIFY(done[0][0].toBool());
        QVERIFY(QFile::exists(work.filePath("exports/Export me/e1.jpg")));
        QVERIFY(progress.size() >= 1);
        c.exportToZip(album, work.filePath("exports/export.zip"));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 8000);
        QVERIFY(done[1][0].toBool());
        QVERIFY(QFileInfo(work.filePath("exports/export.zip")).size() > 100);
        // nothing to export from an unknown album: reported, not crashed
        c.exportToZip(424242, work.filePath("exports/none.zip"));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 8000);
        QVERIFY(!done[2][0].toBool());
    }
    void withoutAccountAlbumsStayLocal()
    {
        AlbumController c(nullptr);
        QSignalSpy done(&c, &AlbumController::syncFinished);
        c.setSyncDelayMs(10);
        c.createAlbum("Local only");
        c.syncNow();
        QTest::qWait(150);
        QCOMPARE(c.syncState(), int(AlbumController::SyncNoAccount));
        QCOMPARE(AlbumRepository().dirtyAlbums().size(), 1);
        QCOMPARE(AlbumRepository().albums().size(), 1);
    }
};

QTEST_GUILESS_MAIN(tst_AlbumController)
#include "tst_albumcontroller.moc"
