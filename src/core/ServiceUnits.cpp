#include "ServiceUnits.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace ServiceUnits {

namespace {

// systemd: double quotes protect spaces, backslash and quote are escaped, '%' is a specifier and must be doubled
QString quoted(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    out.replace(QLatin1Char('%'), QStringLiteral("%%"));
    return QLatin1Char('"') + out + QLatin1Char('"');
}

bool write(const QString &path, const QString &content)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(content.toUtf8());
    return f.commit();
}
}

QString unitName(Kind kind, bool timer)
{
    return QStringLiteral("galgal-linux-%1.%2").arg(kind == Kind::Analyze ? QStringLiteral("analyze") : QStringLiteral("backup"), timer ? QStringLiteral("timer") : QStringLiteral("service"));
}

QString serviceUnit(Kind kind, const Spec &spec)
{
    return QStringLiteral(
               "[Unit]\n"
               "Description=%1\n"
               "\n"
               "[Service]\n"
               "Type=oneshot\n"
               "ExecStart=%2 %3\n"
               "CPUQuota=100%%\n"
               "Nice=19\n"
               "IOSchedulingClass=idle\n"
               "SuccessExitStatus=75 78\n")
        .arg(kind == Kind::Analyze ? QStringLiteral("galgal-linux background analysis (faces, labels, text)") : QStringLiteral("galgal-linux background backup to Nextcloud"),
             quoted(spec.exePath), kind == Kind::Analyze ? QStringLiteral("--analyze") : QStringLiteral("--backup"));
}

QString timerUnit(Kind kind, const Spec &spec)
{
    return QStringLiteral(
               "[Unit]\n"
               "Description=%1\n"
               "\n"
               "[Timer]\n"
               "OnBootSec=10min\n"
               "OnUnitActiveSec=%2min\n"
               "Persistent=true\n"
               "\n"
               "[Install]\n"
               "WantedBy=timers.target\n")
        .arg(kind == Kind::Analyze ? QStringLiteral("Runs the galgal-linux background analysis regularly") : QStringLiteral("Runs the galgal-linux backup regularly"))
        .arg(qMax(15, spec.intervalMinutes));
}

QString analyzeService(const Spec &spec)
{
    return serviceUnit(Kind::Analyze, spec);
}

QString analyzeTimer(const Spec &spec)
{
    return timerUnit(Kind::Analyze, spec);
}

QString defaultUnitDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/systemd/user");
}

bool install(const QString &unitDir, const Spec &spec, Kind kind)
{
    return QDir().mkpath(unitDir) && write(unitDir + QLatin1Char('/') + unitName(kind, false), serviceUnit(kind, spec))
        && write(unitDir + QLatin1Char('/') + unitName(kind, true), timerUnit(kind, spec));
}

bool remove(const QString &unitDir, Kind kind)
{
    bool ok = true;
    for (const QString &name : {unitName(kind, false), unitName(kind, true)}) {
        const QString p = unitDir + QLatin1Char('/') + name;
        ok = (!QFile::exists(p) || QFile::remove(p)) && ok;
    }
    return ok;
}

Runner systemctlRunner()
{
    return [](const QStringList &args) {
        QProcess p;
        p.start(QStringLiteral("systemctl"), args);
        if (!p.waitForFinished(15000)) {
            p.kill();
            return RunResult{-1, QString()};
        }
        return RunResult{p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, QString::fromUtf8(p.readAllStandardOutput())};
    };
}

bool enable(const Runner &run, Kind kind)
{
    const QString kTimer = unitName(kind, true);
    return run({QStringLiteral("--user"), QStringLiteral("daemon-reload")}).exitCode == 0
        && run({QStringLiteral("--user"), QStringLiteral("enable"), QStringLiteral("--now"), kTimer}).exitCode == 0;
}

bool disable(const Runner &run, Kind kind)
{
    const QString kTimer = unitName(kind, true);
    const bool off = run({QStringLiteral("--user"), QStringLiteral("disable"), QStringLiteral("--now"), kTimer}).exitCode == 0;
    run({QStringLiteral("--user"), QStringLiteral("daemon-reload")});
    return off;
}

Status status(const QString &unitDir, const Runner &run, Kind kind)
{
    const QString kService = unitName(kind, false), kTimer = unitName(kind, true);
    Status st;
    st.installed = QFile::exists(unitDir + QLatin1Char('/') + kService) && QFile::exists(unitDir + QLatin1Char('/') + kTimer);
    if (!st.installed) {
        return st;
    }
    const RunResult en = run({QStringLiteral("--user"), QStringLiteral("is-enabled"), kTimer});
    st.enabled = en.exitCode == 0 && en.output.trimmed() == QLatin1String("enabled");
    const RunResult show = run({QStringLiteral("--user"), QStringLiteral("show"), kService, QStringLiteral("-p"), QStringLiteral("Result,ExecMainExitTimestamp")});
    for (const QString &line : show.output.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1String("Result="))) {
            st.lastResult = line.mid(7).trimmed();
        } else if (line.startsWith(QLatin1String("ExecMainExitTimestamp="))) {
            st.lastRunText = line.mid(22).trimmed();
        }
    }
    return st;
}

}
