#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "ServiceUnits.h"

class tst_ServiceUnits : public QObject
{
    Q_OBJECT
    static QString slurp(const QString &p)
    {
        QFile f(p);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }

private Q_SLOTS:
    void unitsContainTheLimits()
    {
        const ServiceUnits::Spec spec{"/usr/bin/galgal-linux", 45};
        const QString service = ServiceUnits::analyzeService(spec);
        QVERIFY(service.contains("CPUQuota=100%"));
        QVERIFY(service.contains("Nice=19"));
        QVERIFY(service.contains("IOSchedulingClass=idle"));
        QVERIFY(service.contains("Type=oneshot"));
        QVERIFY(service.contains("SuccessExitStatus=75 78")); // "busy" and "nothing to do" are not failures
        QVERIFY(service.contains("ExecStart=\"/usr/bin/galgal-linux\" --analyze"));
        const QString timer = ServiceUnits::analyzeTimer(spec);
        QVERIFY(timer.contains("OnUnitActiveSec=45min"));
        QVERIFY(timer.contains("Persistent=true"));
        QVERIFY(timer.contains("WantedBy=timers.target"));
        QVERIFY(ServiceUnits::analyzeTimer({"/x", 0}).contains("OnUnitActiveSec=15min")); // never more often than every 15 min
    }
    void exeWithSpacesIsQuoted()
    {
        const QString s = ServiceUnits::analyzeService({"/opt/My Apps/galgal \"x\" 100%/galgal-linux", 60});
        QVERIFY(s.contains("ExecStart=\"/opt/My Apps/galgal \\\"x\\\" 100%%/galgal-linux\" --analyze"));
    }
    void installWritesIntoTheGivenDirectoryOnly()
    {
        QTemporaryDir dir;
        const QString unitDir = dir.filePath("systemd/user");
        QVERIFY(ServiceUnits::install(unitDir, {"/usr/bin/galgal-linux", 60}));
        QVERIFY(QFile::exists(unitDir + "/galgal-linux-analyze.service"));
        QVERIFY(QFile::exists(unitDir + "/galgal-linux-analyze.timer"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot), QStringList{"systemd"});
        QVERIFY(slurp(unitDir + "/galgal-linux-analyze.timer").contains("60min"));
        // reinstalling with another interval replaces the file
        QVERIFY(ServiceUnits::install(unitDir, {"/usr/bin/galgal-linux", 90}));
        QVERIFY(slurp(unitDir + "/galgal-linux-analyze.timer").contains("90min"));
    }
    void removeDeletesBoth()
    {
        QTemporaryDir dir;
        QVERIFY(ServiceUnits::install(dir.path(), {"/usr/bin/galgal-linux", 60}));
        QVERIFY(ServiceUnits::remove(dir.path()));
        QVERIFY(!QFile::exists(dir.filePath("galgal-linux-analyze.service")));
        QVERIFY(!QFile::exists(dir.filePath("galgal-linux-analyze.timer")));
        QVERIFY(ServiceUnits::remove(dir.path())); // nothing left is fine
    }
    void enableCallsSystemctlUserWithTheRightArguments()
    {
        QList<QStringList> calls;
        const ServiceUnits::Runner runner = [&](const QStringList &args) {
            calls << args;
            return ServiceUnits::RunResult{0, QString()};
        };
        QVERIFY(ServiceUnits::enable(runner));
        QVERIFY(ServiceUnits::disable(runner));
        QCOMPARE(calls.size(), 4); // daemon-reload + enable, disable (+ daemon-reload after removal is the caller's)
        QCOMPARE(calls[0], (QStringList{"--user", "daemon-reload"}));
        QCOMPARE(calls[1], (QStringList{"--user", "enable", "--now", "galgal-linux-analyze.timer"}));
        QCOMPARE(calls[2], (QStringList{"--user", "disable", "--now", "galgal-linux-analyze.timer"}));
        QCOMPARE(calls[3], (QStringList{"--user", "daemon-reload"}));
        const ServiceUnits::Runner failing = [](const QStringList &) { return ServiceUnits::RunResult{1, QString()}; };
        QVERIFY(!ServiceUnits::enable(failing));
    }
    void statusCombinesFilesAndSystemctl()
    {
        QTemporaryDir dir;
        const ServiceUnits::Runner runner = [](const QStringList &args) {
            if (args.contains("is-enabled")) {
                return ServiceUnits::RunResult{0, "enabled\n"};
            }
            if (args.contains("show")) {
                return ServiceUnits::RunResult{0, "Result=success\nExecMainExitTimestamp=Sat 2026-10-24 10:00:00 CEST\n"};
            }
            return ServiceUnits::RunResult{0, QString()};
        };
        auto st = ServiceUnits::status(dir.path(), runner);
        QVERIFY(!st.installed);
        QVERIFY(!st.enabled); // without unit files "enabled" from systemctl is not believed
        QVERIFY(ServiceUnits::install(dir.path(), {"/usr/bin/galgal-linux", 60}));
        st = ServiceUnits::status(dir.path(), runner);
        QVERIFY(st.installed);
        QVERIFY(st.enabled);
        QCOMPARE(st.lastResult, QString("success"));
        QCOMPARE(st.lastRunText, QString("Sat 2026-10-24 10:00:00 CEST"));
    }
};

QTEST_GUILESS_MAIN(tst_ServiceUnits)
#include "tst_serviceunits.moc"
