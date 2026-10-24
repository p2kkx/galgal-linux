#include <KLocalizedString>
#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "MemoryCredentialStore.h"
#include "NextcloudController.h"

class tst_NextcloudController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    static QByteArray jpeg()
    {
        QImage img(40, 30, QImage::Format_RGB32);
        img.fill(Qt::blue);
        QByteArray out;
        QBuffer b(&out);
        b.open(QIODevice::WriteOnly);
        img.save(&b, "JPEG");
        return out;
    }
    struct Env {
        MemoryCredentialStore *store;
        std::unique_ptr<NextcloudController> c;
    };
    Env make()
    {
        auto store = std::make_unique<MemoryCredentialStore>();
        MemoryCredentialStore *raw = store.get();
        auto c = std::make_unique<NextcloudController>(std::move(store), work.filePath(QString("cache%1").arg(counter)), work.filePath(QString("data%1").arg(counter)));
        return {raw, std::move(c)};
    }
    static int cloudRows()
    {
        int n = 0;
        for (const MediaRecord &r : MediaRepository().list(SortMode::Name, false)) {
            n += r.source != 0;
        }
        return n;
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("nc%1.db").arg(++counter)))); }

    void connectStoresPasswordOnlyInCredentialStore()
    {
        FakeNextcloud nc;
        auto env = make();
        QSignalSpy account(env.c.get(), &NextcloudController::accountChanged);
        QSignalSpy url(env.c.get(), &NextcloudController::loginUrlReady);
        QVERIFY(!env.c->connected());
        env.c->login(nc.url());
        QVERIFY(env.c->loginRunning());
        QTRY_COMPARE_WITH_TIMEOUT(url.size(), 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(nc.requestCount("POST") >= 2, 5000);
        nc.completeLogin("alice", "APP-PW-1");
        QTRY_COMPARE_WITH_TIMEOUT(account.size(), 1, 8000);
        QVERIFY(env.c->connected());
        QVERIFY(!env.c->loginRunning());
        QCOMPARE(env.c->loginName(), QString("alice"));
        QCOMPARE(env.c->account().server, nc.url());
        QCOMPARE(env.store->password(env.c->account().credentialKey()), QString("APP-PW-1"));
        // nothing secret in anything that is written for the user to see
        QVERIFY(!env.c->status().contains("APP-PW-1"));
        const auto acc = account[0][0].value<NextcloudAccount>();
        QCOMPARE(acc.loginName, QString("alice"));
    }
    void disconnectCleansUp()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/a.jpg", jpeg());
        auto env = make();
        env.c->setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        env.store->setPassword(env.c->account().credentialKey(), "secret");
        QSignalSpy done(env.c.get(), &NextcloudController::refreshFinished);
        env.c->setSelectedFolders({"/Fotos"}); // starts a refresh
        QTRY_VERIFY_WITH_TIMEOUT(done.size() >= 1, 8000);
        QCOMPARE(cloudRows(), 1);
        // a local + cloud row turns back into a plain local row
        MediaRecord both;
        both.path = "/home/u/Nextcloud/x.jpg";
        both.folder = "/home/u/Nextcloud";
        both.name = "x.jpg";
        const qint64 id = MediaRepository().upsert(both);
        MediaRepository().updateCloud(id, 2, "/x.jpg", "e", 0);
        QSignalSpy account(env.c.get(), &NextcloudController::accountChanged);
        env.c->disconnectAccount();
        QVERIFY(!env.c->connected());
        QCOMPARE(account.size(), 1);
        QVERIFY(!account[0][0].value<NextcloudAccount>().isValid());
        QVERIFY(env.store->m_values.isEmpty()); // keychain entry gone
        QCOMPARE(cloudRows(), 0);
        QCOMPARE(MediaRepository().get(id)->source, 0);
        QVERIFY(MediaRepository().get(id)->remotePath.isEmpty());
        QVERIFY(env.c->selectedFolders().isEmpty());
    }
    void selectionChangeTriggersRefresh()
    {
        FakeNextcloud nc;
        nc.putFile("/A/a.jpg", jpeg());
        nc.putFile("/B/b.jpg", jpeg());
        auto env = make();
        env.c->setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        QSignalSpy done(env.c.get(), &NextcloudController::refreshFinished);
        env.c->setSelectedFolders({"/A"});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 8000);
        QCOMPARE(cloudRows(), 1);
        env.c->setSelectedFolders({"/A", "/B"});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 8000);
        QCOMPARE(cloudRows(), 2);
        QCOMPARE(env.c->selectedFolders(), (QStringList{"/A", "/B"}));
    }
    void statusShowsOfflineAndUnauthorized()
    {
        FakeNextcloud nc;
        nc.putFile("/A/a.jpg", jpeg());
        auto env = make();
        env.c->setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        env.c->setSelectedFolders({"/A"});
        QSignalSpy done(env.c.get(), &NextcloudController::refreshFinished);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 8000);
        QCOMPARE(env.c->state(), int(NextcloudController::Connected));
        nc.setOffline(true);
        env.c->refreshNow(true);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 8000);
        QCOMPARE(env.c->state(), int(NextcloudController::Offline));
        QCOMPARE(cloudRows(), 1); // still there
        nc.setOffline(false);
        nc.setCredentials("alice", "changed-on-server"); // app password revoked
        env.c->refreshNow(true);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 8000);
        QCOMPARE(env.c->state(), int(NextcloudController::Unauthorized));
        QVERIFY(!env.c->status().isEmpty());
        QCOMPARE(cloudRows(), 1);
    }
    void disconnectDuringARefreshLeavesNothingBehind()
    {
        FakeNextcloud nc;
        for (int i = 0; i < 40; ++i) {
            nc.putFile(QString("/A/img%1.jpg").arg(i), jpeg());
        }
        auto env = make();
        env.c->setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        env.c->setSelectedFolders({"/A"}); // a refresh is on its way
        QSignalSpy done(env.c.get(), &NextcloudController::refreshFinished);
        env.c->disconnectAccount();         // … and the user disconnects at once
        QTRY_VERIFY_WITH_TIMEOUT(done.size() >= 1, 8000);
        QTest::qWait(100);
        QCOMPARE(cloudRows(), 0);
        QVERIFY(env.c->selectedFolders().isEmpty());
        QVERIFY(!env.c->connected());
    }
    void listFolderAnswersAsynchronously()
    {
        FakeNextcloud nc;
        nc.putFile("/A/sub/x.jpg", jpeg());
        nc.putFile("/A/y.jpg", jpeg());
        auto env = make();
        env.c->setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        QSignalSpy listed(env.c.get(), &NextcloudController::folderListed);
        env.c->listFolder("/A");
        QTRY_COMPARE_WITH_TIMEOUT(listed.size(), 1, 8000);
        QCOMPARE(listed[0][0].toString(), QString("/A"));
        const QVariantList entries = listed[0][1].toList();
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries[0].toMap()["name"].toString(), QString("sub")); // folders first
        QVERIFY(entries[0].toMap()["isDir"].toBool());
        QVERIFY(listed[0][2].toBool());
    }
    void operationsGoThroughCloudOps()
    {
        FakeNextcloud nc;
        nc.putFile("/A/a.jpg", jpeg());
        auto env = make();
        env.c->setAccount(NextcloudAccount{nc.url(), "alice"}, "secret");
        env.c->setSelectedFolders({"/A"});
        QSignalSpy refreshed(env.c.get(), &NextcloudController::refreshFinished);
        QTRY_COMPARE_WITH_TIMEOUT(refreshed.size(), 1, 8000);
        qint64 id = 0;
        for (const MediaRecord &r : MediaRepository().list(SortMode::Name, false)) {
            id = r.source == 1 ? r.id : id;
        }
        QVERIFY(id > 0);
        const QString dl = work.filePath("downloads");
        env.c->setDownloadFolder(dl);
        QSignalSpy op(env.c.get(), &NextcloudController::operationFinished);
        env.c->saveLocally({id});
        QTRY_COMPARE_WITH_TIMEOUT(op.size(), 1, 8000);
        QVERIFY(op[0][0].toBool());
        QVERIFY(QFile::exists(dl + "/a.jpg"));
        env.c->rotate(id, true);
        QTRY_COMPARE_WITH_TIMEOUT(op.size(), 2, 8000);
        QVERIFY2(op[1][0].toBool(), qPrintable(op[1][1].toString()));
        env.c->remove({id}, int(CloudOps::DeleteScope::CloudOnly));
        QTRY_COMPARE_WITH_TIMEOUT(op.size(), 3, 8000);
        QVERIFY(op[2][0].toBool());
        QVERIFY(!nc.exists("/A/a.jpg"));
        QVERIFY(!MediaRepository().get(id).has_value());
        QCOMPARE(env.c->cloudKind({id}), 0); // gone: nothing cloud-ish left
    }
};

QTEST_GUILESS_MAIN(tst_NextcloudController)
#include "tst_nextcloudcontroller.moc"
