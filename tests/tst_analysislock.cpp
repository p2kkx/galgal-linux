#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "AnalysisLock.h"
#include "PowerState.h"

class tst_AnalysisLock : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void secondProcessCannotAcquire()
    {
        QTemporaryDir dir;
        auto first = AnalysisLock::tryAcquire(dir.path());
        QVERIFY(first);
        QVERIFY(!AnalysisLock::tryAcquire(dir.path())); // a second holder, same file
        QFile f(dir.filePath("analysis.lock"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll().trimmed().toLongLong(), qint64(QCoreApplication::applicationPid()));
    }
    void lockIsReleasedOnDestruction()
    {
        QTemporaryDir dir;
        {
            auto lock = AnalysisLock::tryAcquire(dir.path());
            QVERIFY(lock);
        }
        QVERIFY(AnalysisLock::tryAcquire(dir.path()));
    }
    void staleLockOfADeadProcessIsTaken()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("analysis.lock")); // left behind by a process that died: content, but no flock held
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("999999999\n");
        f.close();
        auto lock = AnalysisLock::tryAcquire(dir.path());
        QVERIFY(lock);
        QFile g(dir.filePath("analysis.lock"));
        QVERIFY(g.open(QIODevice::ReadOnly));
        QCOMPARE(g.readAll().trimmed().toLongLong(), qint64(QCoreApplication::applicationPid())); // pid replaced
    }
    void missingDirectoryIsCreatedAndUnwritableOneFailsCleanly()
    {
        QTemporaryDir dir;
        QVERIFY(AnalysisLock::tryAcquire(dir.filePath("a/b/c")));
        QVERIFY(!AnalysisLock::tryAcquire("/proc/definitely/not/writable"));
    }
    void powerStateReadsMainsAndBatteries()
    {
        QTemporaryDir root;
        auto supply = [&](const QString &name, const QString &type, const QString &online) {
            QVERIFY(QDir().mkpath(root.filePath(name)));
            QFile t(root.filePath(name + "/type"));
            QVERIFY(t.open(QIODevice::WriteOnly));
            t.write(type.toUtf8() + "\n");
            t.close();
            if (!online.isEmpty()) {
                QFile o(root.filePath(name + "/online"));
                QVERIFY(o.open(QIODevice::WriteOnly));
                o.write(online.toUtf8() + "\n");
            }
        };
        QVERIFY(PowerState::onAcPower(root.path())); // no supplies at all (desktop): counts as plugged in
        supply("BAT0", "Battery", "");
        QVERIFY(!PowerState::onAcPower(root.path()));  // battery only
        supply("AC", "Mains", "0");
        QVERIFY(!PowerState::onAcPower(root.path()));  // mains unplugged
        supply("AC", "Mains", "1");
        QVERIFY(PowerState::onAcPower(root.path()));
    }
};

QTEST_GUILESS_MAIN(tst_AnalysisLock)
#include "tst_analysislock.moc"
