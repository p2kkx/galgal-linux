#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "BackupController.h"
#include "BackupRepository.h"
#include "Database.h"
#include "FakeNextcloud.h"

class tst_BackupController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    QString src;

    QVariantMap opts(const QString &ext = {})
    {
        return {{"includeSub", true}, {"unmeteredOnly", false}, {"skipHidden", true}, {"excludedExt", ext}};
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init()
    {
        QVERIFY(Database::open(work.filePath(QString("c%1.db").arg(++counter))));
        src = work.filePath(QString("src%1").arg(counter));
        QDir().mkpath(src);
    }

    void controllerAddsEditsRemovesPairsAndValidatesPaths()
    {
        BackupController c(work.path(), {});
        QSignalSpy changed(&c, &BackupController::pairsChanged);
        QCOMPARE(c.addPair(src, "Backup/Photos/", opts("tmp")), QString()); // normalised to /Backup/Photos
        QCOMPARE(c.pairs().size(), 1);
        const QVariantMap p = c.pairs()[0].toMap();
        QCOMPARE(p["remotePath"].toString(), QString("/Backup/Photos"));
        QCOMPARE(p["excludedExt"].toString(), QString("tmp"));
        QCOMPARE(changed.size(), 1);
        // validation
        QVERIFY(!c.addPair(work.filePath("nope"), "/B", opts()).isEmpty());   // local folder must exist
        QVERIFY(!c.addPair(src, "", opts()).isEmpty());                       // remote must not be empty
        QVERIFY(!c.addPair(src, "/", opts()).isEmpty());                      // nor the whole Nextcloud
        QVERIFY(!c.addPair(src, "/a/../..", opts()).isEmpty());               // nor escape upwards
        QCOMPARE(c.pairs().size(), 1);
        // edit
        QCOMPARE(c.updatePair(p["id"].toLongLong(), src, "/Other", opts()), QString());
        QCOMPARE(c.pairs()[0].toMap()["remotePath"].toString(), QString("/Other"));
        QVERIFY(!c.updatePair(p["id"].toLongLong(), src, "/", opts()).isEmpty());
        c.removePair(p["id"].toLongLong());
        QVERIFY(c.pairs().isEmpty());
    }
    void runNowUploadsReportsAndLinks()
    {
        FakeNextcloud nc;
        QFile f(src + "/a.txt");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("hello");
        f.close();
        BackupController c(work.path(), [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); });
        c.addPair(src, "/Backup/x", opts());
        QSignalSpy done(&c, &BackupController::runFinished);
        c.runNow();
        QVERIFY(c.running());
        c.runNow(); // ignored while running
        QVERIFY(done.wait(10000));
        QVERIFY(!c.running());
        QCOMPARE(done[0][0].toString(), QString("done"));
        QCOMPARE(done[0][1].toInt(), 1);
        QCOMPARE(nc.file("/Backup/x/a.txt"), QByteArray("hello"));
        QCOMPARE(c.pairs()[0].toMap()["lastSyncMs"].toLongLong() > 0, true);
        QCOMPARE(c.log().size(), 1);
    }
    void runWhileAnotherProcessBacksUpIsBusy()
    {
        FakeNextcloud nc;
        BackupController c(work.path(), [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); });
        c.addPair(src, "/B", opts());
        auto lock = AnalysisLock::tryAcquire(work.path(), "backup");
        QVERIFY(lock);
        QSignalSpy done(&c, &BackupController::runFinished);
        c.runNow();
        QVERIFY(done.wait(5000));
        QCOMPARE(done[0][0].toString(), QString("busy"));
    }
    void runWithoutAccountSaysSo()
    {
        BackupController c(work.path(), [] { return std::unique_ptr<WebDavClient>(); });
        c.addPair(src, "/B", opts());
        QSignalSpy done(&c, &BackupController::runFinished);
        c.runNow();
        QVERIFY(done.wait(5000));
        QCOMPARE(done[0][0].toString(), QString("unauthorized"));
    }
    void serviceToggleInstallsTheBackupUnits()
    {
        QTemporaryDir units;
        QList<QStringList> calls;
        BackupController c(work.path(), {});
        c.setUnitDir(units.path());
        c.setExePath("/usr/bin/galgal-linux");
        c.setServiceRunner([&](const QStringList &a) { calls << a; return ServiceUnits::RunResult{0, a.contains("is-enabled") ? "enabled\n" : QString()}; });
        QVERIFY(c.setServiceEnabled(true, 720));
        QVERIFY(QFile::exists(units.filePath("galgal-linux-backup.timer")));
        QVERIFY(!QFile::exists(units.filePath("galgal-linux-analyze.timer")));
        QVERIFY(c.serviceEnabled());
        QVERIFY(c.setServiceEnabled(false, 720));
        QVERIFY(!c.serviceInstalled());
    }
};

QTEST_GUILESS_MAIN(tst_BackupController)
#include "tst_backupcontroller.moc"
