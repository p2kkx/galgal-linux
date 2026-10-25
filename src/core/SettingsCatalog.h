#pragma once

#include <QString>
#include <QStringList>

// Which section of the settings window a setting belongs to. Every key of Settings.kcfg is in exactly one section
// (the test reads the kcfg file), "Hidden" holds view state that is never shown as a setting.
namespace SettingsCatalog {
enum Section { Appearance, Library, Nextcloud, Analysis, Backup, Hidden };
Section section(const QString &key);
QStringList keysIn(Section section);
QStringList allKeys();
QString title(Section section);    // translated
QString iconName(Section section);
}
