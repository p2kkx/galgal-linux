#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "AnalysisLock.h"
#include "BackupRepository.h"
#include "BackupService.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "FileTimes.h"
#include "MediaRepository.h"
#include "ServiceUnits.h"

class tst_BackupService : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    QString src;

    static std::function<std::unique_ptr<WebDavClient>()> factory(const FakeNextcloud &nc)
    {
        return [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); };
    }
    void write(const QString &rel, const QByteArray &data)
    {
        const QString p = src + "/" + rel;
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
        f.close();
        const timespec when{1577836800, 0};
        FileTimes::restore(p, {when, when});
    }
    qint64 mediaRow(const QString &rel, int source = 0)
    {
        const QFileInfo fi(src + "/" + rel);
        MediaRecord r;
        r.path = fi.absoluteFilePath();
        r.folder = fi.absolutePath();
        r.name = fi.fileName();
        r.size = fi.size();
        r.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        r.type = MediaType::Photo;
        r.source = source;
        return MediaRepository().upsert(r);
    }
    BackupPair pair(const QString &remote = "/Backup/p")
    {
        BackupPair p;
        p.localPath = src;
        p.remotePath = remote;
        p.unmeteredOnly = false;
        p.id = BackupRepository().addPair(p);
        return p;
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init()
    {
        QVERIFY(Database::open(work.filePath(QString("s%1.db").arg(++counter))));
        src = work.filePath(QString("src%1").arg(counter));
        QDir().mkpath(src);
    }

    void unitsForBothServicesDoNotCollide()
    {
        const ServiceUnits::Spec spec{"/usr/bin/galgal-linux", 60};
        QVERIFY(ServiceUnits::serviceUnit(ServiceUnits::Kind::Analyze, spec).contains("--analyze"));
        const QString backup = ServiceUnits::serviceUnit(ServiceUnits::Kind::Backup, spec);
        QVERIFY(backup.contains("--backup"));
        QVERIFY(backup.contains("Nice=19"));
        QVERIFY(backup.contains("IOSchedulingClass=idle"));
        QVERIFY(ServiceUnits::unitName(ServiceUnits::Kind::Backup, true) != ServiceUnits::unitName(ServiceUnits::Kind::Analyze, true));
        QTemporaryDir dir;
        QVERIFY(ServiceUnits::install(dir.path(), spec, ServiceUnits::Kind::Analyze));
        QVERIFY(ServiceUnits::install(dir.path(), {"/usr/bin/galgal-linux", 120}, ServiceUnits::Kind::Backup));
        QVERIFY(QFile::exists(dir.filePath("galgal-linux-analyze.timer")));
        QVERIFY(QFile::exists(dir.filePath("galgal-linux-backup.timer")));
        QVERIFY(ServiceUnits::remove(dir.path(), ServiceUnits::Kind::Backup));
        QVERIFY(QFile::exists(dir.filePath("galgal-linux-analyze.timer"))); // the other one stays
        QVERIFY(!QFile::exists(dir.filePath("galgal-linux-backup.service")));
        QList<QStringList> calls;
        const ServiceUnits::Runner run = [&](const QStringList &a) { calls << a; return ServiceUnits::RunResult{0, "enabled\n"}; };
        QVERIFY(ServiceUnits::enable(run, ServiceUnits::Kind::Backup));
        QCOMPARE(calls.last(), (QStringList{"--user", "enable", "--now", "galgal-linux-backup.timer"}));
    }
    void locksAreSeparatePerService()
    {
        QTemporaryDir dir;
        auto analysis = AnalysisLock::tryAcquire(dir.path());
        QVERIFY(analysis);
        auto backup = AnalysisLock::tryAcquire(dir.path(), "backup");
        QVERIFY(backup); // not blocked by the analysis
        QVERIFY(!AnalysisLock::tryAcquire(dir.path(), "backup"));
        QVERIFY(!AnalysisLock::tryAcquire(dir.path()));
    }
    void linkerMergesOnlyUploadedFiles()
    {
        FakeNextcloud nc;
        write("up.jpg", "uploaded");
        write("later.jpg", "uploaded too");
        write("never.jpg", "local only");
        const BackupPair p = pair();
        Q_UNUSED(p);
        // upload only two of the three: never.jpg is not there during the first run
        QFile::rename(src + "/never.jpg", work.filePath("never.jpg.moved"));
        BackupService::runAll(factory(nc), {}, nullptr);
        QFile::rename(work.filePath("never.jpg.moved"), src + "/never.jpg");
        const qint64 up = mediaRow("up.jpg"), later = mediaRow("later.jpg"), never = mediaRow("never.jpg");
        // a cloud-only row of the uploaded file exists already (online folder listing) and carries a favourite
        MediaRecord cloud;
        cloud.path = "nextcloud:/Backup/p/up.jpg";
        cloud.folder = "nextcloud:/Backup/p";
        cloud.name = "up.jpg";
        cloud.type = MediaType::Photo;
        cloud.source = 1;
        const qint64 cloudId = MediaRepository().upsert(cloud);
        MediaRepository().updateCloud(cloudId, 1, "/Backup/p/up.jpg", "etag1", 0);
        MediaRepository().setFavorite(cloudId, true);
        // a file that changed after its upload is not linked
        QFile f(src + "/later.jpg");
        QVERIFY(f.open(QIODevice::Append));
        f.write("edited");
        f.close();
        mediaRow("later.jpg");
        QCOMPARE(BackupService::linkUploaded(), 1);
        QCOMPARE(MediaRepository().get(up)->source, 2);
        QCOMPARE(MediaRepository().get(up)->remotePath, QString("/Backup/p/up.jpg"));
        QVERIFY(MediaRepository().get(up)->favorite); // the cloud-only row was merged in
        QVERIFY(!MediaRepository().get(cloudId).has_value());
        QCOMPARE(MediaRepository().get(later)->source, 0);
        QCOMPARE(MediaRepository().get(never)->source, 0);
        QCOMPARE(BackupService::linkUploaded(), 0); // idempotent
    }
    void exitCodes()
    {
        FakeNextcloud nc;
        BackupService::Summary none = BackupService::runAll(factory(nc), {}, nullptr);
        QCOMPARE(BackupService::exitCodeFor(none), BackupService::kExitNothingToDo); // no pairs
        write("a.txt", "a");
        pair();
        QCOMPARE(BackupService::exitCodeFor(BackupService::runAll(factory(nc), {}, nullptr)), BackupService::kExitOk);
        write("b.txt", "b");
        nc.setOffline(true);
        QCOMPARE(BackupService::exitCodeFor(BackupService::runAll(factory(nc), {}, nullptr)), BackupService::kExitUnavailable);
        nc.setOffline(false);
        // a pair whose local folder vanished counts as a failure
        BackupPair gone;
        gone.localPath = work.filePath("does-not-exist");
        gone.remotePath = "/Backup/gone";
        gone.id = BackupRepository().addPair(gone);
        QCOMPARE(BackupService::exitCodeFor(BackupService::runAll(factory(nc), {}, nullptr)), BackupService::kExitSomeFailed);
    }
};

QTEST_GUILESS_MAIN(tst_BackupService)
#include "tst_backupservice.moc"
