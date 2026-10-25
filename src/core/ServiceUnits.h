#pragma once

#include <QString>
#include <QStringList>
#include <functional>

// systemd user units that run `galgal-linux --analyze` in the background at low priority.
namespace ServiceUnits {

enum class Kind { Analyze, Backup };

struct Spec {
    QString exePath;
    int intervalMinutes = 60; // never below 15
};
struct RunResult {
    int exitCode = -1;
    QString output;
};
// Runs `systemctl <args>`; replaceable so that tests never talk to systemd.
using Runner = std::function<RunResult(const QStringList &args)>;
Runner systemctlRunner();

struct Status {
    bool installed = false, enabled = false;
    QString lastResult;  // "success", "exit-code", … (empty: never ran)
    QString lastRunText; // as systemd prints it
};

QString analyzeService(const Spec &spec);
QString analyzeTimer(const Spec &spec);
QString serviceUnit(Kind kind, const Spec &spec); // Analyze: "--analyze", Backup: "--backup"
QString timerUnit(Kind kind, const Spec &spec);
QString unitName(Kind kind, bool timer);
QString defaultUnitDir(); // ~/.config/systemd/user

bool install(const QString &unitDir, const Spec &spec, Kind kind = Kind::Analyze); // writes both files (replacing them)
bool remove(const QString &unitDir, Kind kind = Kind::Analyze);                    // deletes both; fine if they are already gone
bool enable(const Runner &run, Kind kind = Kind::Analyze);                         // daemon-reload, enable --now the timer
bool disable(const Runner &run, Kind kind = Kind::Analyze);                        // disable --now the timer, daemon-reload
Status status(const QString &unitDir, const Runner &run, Kind kind = Kind::Analyze);

}
