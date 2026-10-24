#include "ServiceUnits.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace ServiceUnits {

namespace {
const QString kService = QStringLiteral("galgal-linux-analyze.service");
const QString kTimer = QStringLiteral("galgal-linux-analyze.timer");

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

QString analyzeService(const Spec &spec)
{
    return QStringLiteral(
               "[Unit]\n"
               "Description=galgal-linux background analysis (faces, labels, text)\n"
               "\n"
               "[Service]\n"
               "Type=oneshot\n"
               "ExecStart=%1 --analyze\n"
               "CPUQuota=100%%\n"
               "Nice=19\n"
               "IOSchedulingClass=idle\n")
        .arg(quoted(spec.exePath));
}

QString analyzeTimer(const Spec &spec)
{
    return QStringLiteral(
               "[Unit]\n"
               "Description=Runs the galgal-linux background analysis regularly\n"
               "\n"
               "[Timer]\n"
               "OnBootSec=10min\n"
               "OnUnitActiveSec=%1min\n"
               "Persistent=true\n"
               "\n"
               "[Install]\n"
               "WantedBy=timers.target\n")
        .arg(qMax(15, spec.intervalMinutes));
}

QString defaultUnitDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/systemd/user");
}

bool install(const QString &unitDir, const Spec &spec)
{
    return QDir().mkpath(unitDir) && write(unitDir + QLatin1Char('/') + kService, analyzeService(spec))
        && write(unitDir + QLatin1Char('/') + kTimer, analyzeTimer(spec));
}

bool remove(const QString &unitDir)
{
    bool ok = true;
    for (const QString &name : {kService, kTimer}) {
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

bool enable(const Runner &run)
{
    return run({QStringLiteral("--user"), QStringLiteral("daemon-reload")}).exitCode == 0
        && run({QStringLiteral("--user"), QStringLiteral("enable"), QStringLiteral("--now"), kTimer}).exitCode == 0;
}

bool disable(const Runner &run)
{
    const bool off = run({QStringLiteral("--user"), QStringLiteral("disable"), QStringLiteral("--now"), kTimer}).exitCode == 0;
    run({QStringLiteral("--user"), QStringLiteral("daemon-reload")});
    return off;
}

Status status(const QString &unitDir, const Runner &run)
{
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
