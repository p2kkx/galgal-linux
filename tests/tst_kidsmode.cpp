#include <QImage>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "AlbumController.h"
#include "Database.h"
#include "GalleryController.h"
#include "KidsMode.h"
#include "KidsModeController.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "MemoryCredentialStore.h"
#include "NextcloudController.h"
#include "ShareController.h"
#include "TagController.h"

class tst_KidsMode : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    qint64 addJpeg(const QString &name)
    {
        const QString p = work.filePath(name);
        QImage img(20, 20, QImage::Format_RGB32);
        img.fill(Qt::red);
        img.save(p, "JPEG");
        MediaRecord r;
        r.path = p;
        r.folder = work.path();
        r.name = name;
        r.size = QFileInfo(p).size();
        r.mtimeMs = 1000;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }

private Q_SLOTS:
    void init()
    {
        QStandardPaths::setTestModeEnabled(true);
        KidsMode::setActive(false);
        QVERIFY(Database::open(work.filePath(QString("k%1.db").arg(++counter))));
    }
    void cleanup() { KidsMode::setActive(false); }

    void kidsModeBlocksActions()
    {
        const qint64 id = addJpeg("a.jpg");
        GalleryController gallery;
        TagController tags;
        // normal mode: the actions work
        gallery.setFavorite({id}, true);
        QVERIFY(MediaRepository().get(id)->favorite);
        KidsMode::setActive(true);
        // kids mode: nothing changes, nothing is deleted, nothing is shared
        gallery.setFavorite({id}, false);
        QVERIFY(MediaRepository().get(id)->favorite);
        gallery.trash({id});
        gallery.deleteFilesPermanently({id});
        QVERIFY(QFile::exists(work.filePath("a.jpg")));
        QVERIFY(MediaRepository().get(id).has_value());
        tags.addTags({id}, "secret");
        tags.removeTag({id}, "secret");
        QVERIFY(TagRepository().tagsOf(id).isEmpty());
        ShareController share(nullptr);
        QSignalSpy shared(&share, &ShareController::prepared);
        share.prepare({id});
        QCOMPARE(shared.size(), 1); // answered at once, empty
        QCOMPARE(shared[0][0].toMap()["urls"].toStringList().size(), 0);
        AlbumController albums(nullptr);
        QCOMPARE(albums.createAlbum("x"), qint64(0));
        // leaving kids mode gives the actions back
        KidsMode::setActive(false);
        tags.addTags({id}, "free");
        QCOMPARE(TagRepository().tagsOf(id).size(), 1);
    }
    void cloudPicturesCannotBeDeletedOrRotatedInKidsMode()
    {
        FakeNextcloud nc;
        nc.putFile("/P/a.jpg", "cloud picture");
        MediaRecord r;
        r.path = "nextcloud:/P/a.jpg";
        r.folder = "nextcloud:/P";
        r.name = "a.jpg";
        r.size = 13;
        r.mtimeMs = 1000;
        r.type = MediaType::Photo;
        r.source = 1;
        const qint64 id = MediaRepository().upsert(r);
        MediaRepository().updateCloud(id, 1, "/P/a.jpg", "e", 0);
        NextcloudController nextcloud(std::unique_ptr<CredentialStore>(new MemoryCredentialStore), work.filePath("cache"), work.filePath("data"));
        nextcloud.setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        KidsMode::setActive(true);
        nextcloud.remove({id}, int(CloudOps::DeleteScope::CloudOnly));
        nextcloud.rotate(id, true);
        nextcloud.saveLocally({id});
        QTest::qWait(1200);
        QVERIFY(nc.exists("/P/a.jpg"));                    // not deleted
        QCOMPARE(nc.requestCount("PUT"), 0);               // not rotated and re-uploaded
        QCOMPARE(nc.requestCount("DELETE"), 0);
        QCOMPARE(nc.requestCount("GET"), 0);               // not downloaded either
        nextcloud.setSelectedFolders({"/P"});              // settings of the account stay as they are
        QVERIFY(nextcloud.selectedFolders().isEmpty());
        KidsMode::setActive(false);
        nextcloud.remove({id}, int(CloudOps::DeleteScope::CloudOnly));
        QTRY_VERIFY_WITH_TIMEOUT(!nc.exists("/P/a.jpg"), 5000); // works as soon as kids mode is over
    }
    void leavingNeedsConfirmation()
    {
        KidsModeController c;
        c.setEnabled(true);
        QSignalSpy ask(&c, &KidsModeController::exitConfirmationRequested);
        QVERIFY(c.enter());
        QVERIFY(c.active());
        QVERIFY(KidsMode::active());
        c.requestExit();        // the key combination only asks
        QCOMPARE(ask.size(), 1);
        QVERIFY(c.active());
        c.cancelExit();
        QVERIFY(c.active());
        c.requestExit();
        c.confirmExit();
        QVERIFY(!c.active());
        QVERIFY(!KidsMode::active());
        c.confirmExit(); // nothing to confirm any more: harmless
        QVERIFY(!c.active());
    }
    void stateDoesNotSurviveARestart()
    {
        KidsMode::setActive(true); // as if the last session ended in kids mode
        KidsModeController fresh;  // a new start: never locked in
        QVERIFY(!fresh.active());
        QVERIFY(!KidsMode::active());
    }
    void entryOnlyWorksWhenEnabledInSettings()
    {
        KidsModeController c;
        QVERIFY(!c.enabled());
        QVERIFY(!c.enter());
        QVERIFY(!c.active());
        c.setEnabled(true);
        QVERIFY(c.enter());
        c.confirmExit();
        // switching it off while active ends it, nobody stays locked in
        QVERIFY(c.enter());
        c.setEnabled(false);
        QVERIFY(!c.active());
    }
};

QTEST_GUILESS_MAIN(tst_KidsMode)
#include "tst_kidsmode.moc"
