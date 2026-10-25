#include <KLocalizedString>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QtConcurrent>
#include <QFile>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

#include "BackupRepository.h"
#include "BackupRunner.h"
#include "Database.h"
#include "FakeNextcloud.h"
#include "FileTimes.h"

class tst_Backup : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    QString src; // fresh local source folder per test
    static std::function<std::unique_ptr<WebDavClient>()> factory(const FakeNextcloud &nc)
    {
        return [&nc] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, "secret", 3000); };
    }
    void write(const QString &rel, const QByteArray &data, qint64 mtimeSecs = 1577836800)
    {
        const QString p = src + "/" + rel;
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
        f.close();
        const timespec when{mtimeSecs, 0};
        FileTimes::restore(p, {when, when});
    }
    BackupPair addPair(const QString &remote = "/Backup/p1")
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
        QVERIFY(Database::open(work.filePath(QString("b%1.db").arg(++counter))));
        src = work.filePath(QString("src%1").arg(counter));
        QDir().mkpath(src);
    }

    void uploadsNewFilesAndKeepsMtime()
    {
        FakeNextcloud nc;
        write("a/b.txt", "hello");
        write("top.jpg", "jpegdata");
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        const auto s = runner.runPair(p, nullptr);
        QCOMPARE(s.uploaded, 2);
        QCOMPARE(s.failed, 0);
        QCOMPARE(nc.file("/Backup/p1/a/b.txt"), QByteArray("hello"));
        QCOMPARE(nc.file("/Backup/p1/top.jpg"), QByteArray("jpegdata"));
        QCOMPARE(nc.mtimeOf("/Backup/p1/a/b.txt").toSecsSinceEpoch(), qint64(1577836800));
        QVERIFY(BackupRepository().pair(p.id)->lastSyncMs > 0);
        QCOMPARE(BackupRepository().logEntries(10).size(), 2);
    }
    void unchangedFilesAreSkipped()
    {
        FakeNextcloud nc;
        write("a.txt", "one");
        write("b.txt", "two");
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        runner.runPair(p, nullptr);
        nc.clearRequests();
        const auto s = runner.runPair(p, nullptr);
        QCOMPARE(s.uploaded, 0);
        QCOMPARE(s.skipped, 2);
        QCOMPARE(nc.requestCount("PUT"), 0);
    }
    void sameContentInTwoPairsIsUploadedOnce()
    {
        FakeNextcloud nc;
        write("x.txt", "identical");
        const BackupPair p1 = addPair("/Backup/one");
        const QString src2 = work.filePath(QString("other%1").arg(counter));
        QDir().mkpath(src2);
        QFile f(src2 + "/copy.txt");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("identical");
        f.close();
        BackupPair p2;
        p2.localPath = src2;
        p2.remotePath = "/Backup/two";
        p2.unmeteredOnly = false;
        p2.id = BackupRepository().addPair(p2);
        BackupRunner runner(factory(nc), {});
        QCOMPARE(runner.runPair(p1, nullptr).uploaded, 1);
        const auto s = runner.runPair(p2, nullptr);
        QCOMPARE(s.uploaded, 0);
        QCOMPARE(s.skipped, 1);
        QVERIFY(!nc.exists("/Backup/two/copy.txt"));
    }
    void existingRemoteNameIsNeverOverwritten()
    {
        FakeNextcloud nc;
        nc.putFile("/Backup/p1/x.txt", "somebody else's file");
        write("x.txt", "mine");
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        QCOMPARE(runner.runPair(p, nullptr).uploaded, 1);
        QCOMPARE(nc.file("/Backup/p1/x.txt"), QByteArray("somebody else's file"));
        QCOMPARE(nc.file("/Backup/p1/x (2).txt"), QByteArray("mine"));
        // the local file changes later: another new name, the old copies stay
        write("x.txt", "mine, edited", 1600000000);
        QCOMPARE(runner.runPair(p, nullptr).uploaded, 1);
        QCOMPARE(nc.file("/Backup/p1/x (2).txt"), QByteArray("mine"));
        QCOMPARE(nc.file("/Backup/p1/x (3).txt"), QByteArray("mine, edited"));
    }
    void optionsSubfoldersHiddenAndExtensions()
    {
        FakeNextcloud nc;
        write("keep.txt", "k");
        write("sub/deep.txt", "d");
        write(".hidden.txt", "h");
        write(".secret/in.txt", "s");
        write("skip.TMP", "t");
        write("skip2.log", "l");
        BackupPair p = addPair();
        p.excludedExt = "tmp; .log";
        BackupRepository().updatePair(p);
        BackupRunner runner(factory(nc), {});
        QCOMPARE(runner.runPair(p, nullptr).uploaded, 2); // keep.txt and sub/deep.txt
        QVERIFY(nc.exists("/Backup/p1/sub/deep.txt"));
        QVERIFY(!nc.exists("/Backup/p1/.hidden.txt"));
        QVERIFY(!nc.exists("/Backup/p1/skip.TMP"));
        p.includeSub = false;
        p.skipHidden = false;
        BackupRepository().updatePair(p);
        const auto s = runner.runPair(p, nullptr);
        QCOMPARE(s.uploaded, 1); // only .hidden.txt is new; sub/ and .secret/ are not entered
        QVERIFY(nc.exists("/Backup/p1/.hidden.txt"));
        QVERIFY(!nc.exists("/Backup/p1/.secret/in.txt"));
    }
    void serverOfflineStopsCleanlyAndResumes()
    {
        FakeNextcloud nc;
        write("a.txt", "a");
        write("b.txt", "b");
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        nc.setOffline(true);
        const auto off = runner.runPair(p, nullptr);
        QVERIFY(off.offline);
        QCOMPARE(off.uploaded, 0);
        QCOMPARE(BackupRepository().pair(p.id)->lastSyncMs, qint64(0)); // not a successful run
        nc.setOffline(false);
        QCOMPARE(runner.runPair(p, nullptr).uploaded, 2);
        nc.setStatusOverride(401);
        write("c.txt", "c");
        const auto rejected = runner.runPair(p, nullptr);
        QVERIFY(rejected.unauthorized);
        QCOMPARE(rejected.uploaded, 0);
    }
    void fileChangingWhileItIsReadIsRetriedNextRun()
    {
        FakeNextcloud nc;
        write("moving.txt", "version one");
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        bool touched = false;
        runner.setAfterHashHook([&](const QString &path) {
            if (!touched) {
                touched = true;
                QFile f(path);
                f.open(QIODevice::Append);
                f.write(" and more");
            }
        });
        const auto s = runner.runPair(p, nullptr);
        QCOMPARE(s.uploaded, 0);
        QCOMPARE(s.failed, 1);
        QVERIFY(!nc.exists("/Backup/p1/moving.txt"));
        QCOMPARE(runner.runPair(p, nullptr).uploaded, 1); // quiet now
        QCOMPARE(nc.file("/Backup/p1/moving.txt"), QByteArray("version one and more"));
    }
    void fileChangingDuringTheUploadIsNotRecordedAsDone()
    {
        FakeNextcloud nc;
        write("moving.txt", "version one");
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        runner.setAfterUploadHook([&](const QString &path) {
            QFile f(path);
            f.open(QIODevice::Append);
            f.write(" and more");
        });
        const QByteArray oldHash = QCryptographicHash::hash("version one", QCryptographicHash::Sha256).toHex();
        const auto s = runner.runPair(p, nullptr);
        QCOMPARE(s.failed, 1);
        QCOMPARE(s.uploaded, 0);
        QVERIFY(!BackupRepository().uploadByHash(QString::fromLatin1(oldHash))); // the server copy is not what was hashed
        QVERIFY(!BackupRepository().fileState(p.id, "moving.txt"));
        runner.setAfterUploadHook({});
        QCOMPARE(runner.runPair(p, nullptr).uploaded, 1); // tried again, quiet now
    }
    void cancelAbortsARunningUpload()
    {
        FakeNextcloud nc;
        write("big.bin", QByteArray(100000, 'x'));
        const BackupPair p = addPair();
        nc.setSilent(true); // the server accepts and never answers: the upload hangs
        std::atomic_bool cancel{false};
        BackupRunner runner(factory(nc), {});
        QElapsedTimer t;
        t.start();
        auto future = QtConcurrent::run([&] { return runner.runPair(p, &cancel); });
        QTest::qWait(400);
        cancel = true;
        future.waitForFinished();
        QVERIFY2(t.elapsed() < 2500, qPrintable(QString("%1 ms").arg(t.elapsed()))); // the transfer timeout of the client is 3 s
        QVERIFY(future.result().cancelled);
    }
    void specialCharactersInNames()
    {
        FakeNextcloud nc;
        const QStringList names{"a#b.txt", "what?.txt", "with space.txt", "Übergrößen ä.txt", "emoji 🌅.txt", "100%.txt", "plus+and&.txt"};
        for (const QString &n : names) {
            write(n, n.toUtf8());
        }
        const BackupPair p = addPair();
        BackupRunner runner(factory(nc), {});
        const auto s = runner.runPair(p, nullptr);
        QCOMPARE(s.uploaded, int(names.size()));
        QCOMPARE(s.failed, 0);
        for (const QString &n : names) {
            QCOMPARE(nc.file("/Backup/p1/" + n), n.toUtf8());
        }
    }
    void conditionsPauseTheRun()
    {
        FakeNextcloud nc;
        write("a.txt", "a");
        BackupPair p = addPair();
        p.unmeteredOnly = true;
        BackupRepository().updatePair(p);
        AnalysisConditions c;
        c.onlyUnmetered = true;
        c.unmetered = [] { return false; };
        BackupRunner runner(factory(nc), c);
        const auto s = runner.runPair(p, nullptr);
        QVERIFY(s.paused);
        QCOMPARE(s.uploaded, 0);
        c.unmetered = [] { return true; };
        BackupRunner ok(factory(nc), c);
        QCOMPARE(ok.runPair(p, nullptr).uploaded, 1);
        // a pair without the option ignores the metered state
        BackupPair free = addPair("/Backup/free");
        c.unmetered = [] { return false; };
        BackupRunner ignoring(factory(nc), c);
        write("b.txt", "b");
        QCOMPARE(ignoring.runPair(free, nullptr).paused, false);
    }
    void cancelStopsBetweenFiles()
    {
        FakeNextcloud nc;
        for (int i = 0; i < 5; ++i) {
            write(QString("f%1.txt").arg(i), QByteArray::number(i));
        }
        const BackupPair p = addPair();
        std::atomic_bool cancel{false};
        BackupRunner runner(factory(nc), {});
        runner.setAfterHashHook([&](const QString &) { cancel = true; });
        const auto s = runner.runPair(p, &cancel);
        QCOMPARE(s.uploaded, 1);
        cancel = false;
        runner.setAfterHashHook({});
        QCOMPARE(runner.runPair(p, &cancel).uploaded, 4);
    }
    void logKeepsLast5000AndPairRemovalClearsState()
    {
        BackupRepository repo;
        BackupPair p;
        p.localPath = src;
        p.remotePath = "/x";
        p.id = repo.addPair(p);
        for (int i = 0; i < 5100; ++i) {
            repo.log(p.id, QString("f%1").arg(i), "/x/f", true, {});
        }
        repo.prune(5000);
        QCOMPARE(repo.logEntries(10000).size(), 5000);
        QCOMPARE(repo.logEntries(1)[0].file, QString("f5099")); // newest first
        repo.recordFile(p.id, "a.txt", 1, 2, "/x/a.txt");
        QVERIFY(repo.fileState(p.id, "a.txt"));
        repo.removePair(p.id);
        QVERIFY(!repo.fileState(p.id, "a.txt"));
        QVERIFY(repo.pairs().isEmpty());
    }
    void putFileStreamsFromADevice()
    {
        FakeNextcloud nc;
        QByteArray data(3 * 1000 * 1000, 'z');
        data[12345] = 'q';
        QTemporaryFile f(work.filePath("big-XXXXXX"));
        QVERIFY(f.open());
        f.write(data);
        f.seek(0);
        WebDavClient dav(NextcloudAccount{nc.url(), "alice"}, "secret", 5000);
        QVERIFY(dav.mkcolRecursive("/B").ok());
        const auto r = dav.putFile("/B/big.bin", &f, QDateTime::fromSecsSinceEpoch(1577836800, QTimeZone::utc()), true);
        QVERIFY(r.status == 201);
        QCOMPARE(nc.file("/B/big.bin"), data);
        QVERIFY(dav.putFile("/B/big.bin", &f, {}, true).status == 412); // only if new
    }
};

QTEST_GUILESS_MAIN(tst_Backup)
#include "tst_backup.moc"
