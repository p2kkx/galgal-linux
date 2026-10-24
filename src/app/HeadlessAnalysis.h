#pragma once

#include <QString>

// `galgal-linux --analyze`: one analysis run without a window (what the systemd timer starts).
// Exit codes: 0 done (also when nothing was to do), 1 some pictures failed (see the log), 2 database unusable,
// 75 another analysis is running, 78 no analysis step is available (models or libraries missing, or all switched off).
namespace HeadlessAnalysis {
constexpr int kExitOk = 0, kExitSomeFailed = 1, kExitNoDatabase = 2, kExitBusy = 75, kExitNothingAvailable = 78;
int run(const QString &dataDir);
}
