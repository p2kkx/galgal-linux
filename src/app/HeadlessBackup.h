#pragma once

#include <QString>

// `galgal-linux --backup`: back up all pairs without a window (what the systemd timer starts).
// Exit codes: see BackupService (0 ok, 1 some failed, 69 unreachable/login rejected, 75 busy, 78 nothing to do, 2 no database).
namespace HeadlessBackup {
int run(const QString &dataDir);
}
