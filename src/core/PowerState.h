#pragma once

#include <QString>

namespace PowerState {
// True on mains power. A machine without any power supply entries (desktop) counts as plugged in; one with only
// batteries, or with unplugged mains, does not.
bool onAcPower(const QString &sysfsRoot = QStringLiteral("/sys/class/power_supply"));
}
