#include "PowerState.h"

#include <QDir>
#include <QFile>

namespace {
QString readLine(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine()).trimmed() : QString();
}
}

bool PowerState::onAcPower(const QString &sysfsRoot)
{
    const QStringList supplies = QDir(sysfsRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    bool sawMains = false, sawBattery = false;
    for (const QString &name : supplies) {
        const QString type = readLine(sysfsRoot + QLatin1Char('/') + name + QStringLiteral("/type"));
        if (type == QLatin1String("Mains") || type == QLatin1String("USB")) {
            sawMains = true;
            if (readLine(sysfsRoot + QLatin1Char('/') + name + QStringLiteral("/online")) == QLatin1String("1")) {
                return true;
            }
        } else if (type == QLatin1String("Battery")) {
            sawBattery = true;
        }
    }
    return !sawMains && !sawBattery;
}
