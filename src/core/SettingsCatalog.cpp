#include "SettingsCatalog.h"

#include <KLocalizedString>
#include <QMap>

namespace {
const QMap<QString, SettingsCatalog::Section> &catalog()
{
    namespace S = SettingsCatalog;
    static const QMap<QString, S::Section> map{
        {QStringLiteral("themeMode"), S::Appearance},
        {QStringLiteral("designStyle"), S::Appearance},
        {QStringLiteral("columnCount"), S::Appearance},
        {QStringLiteral("logarithmicJumpMarks"), S::Appearance},
        {QStringLiteral("folderViewTiles"), S::Appearance},
        {QStringLiteral("easterEggs"), S::Appearance},
        {QStringLiteral("kidsModeEnabled"), S::Appearance},
        {QStringLiteral("libraryFolders"), S::Library},
        {QStringLiteral("excludedFolders"), S::Library},
        {QStringLiteral("cameraFolder"), S::Library},
        {QStringLiteral("hideHiddenFolders"), S::Library},
        {QStringLiteral("writeTagsToFiles"), S::Library},
        {QStringLiteral("tagMinConfidence"), S::Library},
        {QStringLiteral("ncServer"), S::Nextcloud},
        {QStringLiteral("ncLoginName"), S::Nextcloud},
        {QStringLiteral("ncDownloadFolder"), S::Nextcloud},
        {QStringLiteral("ncStoreThumbnails"), S::Nextcloud},
        {QStringLiteral("collectionsFolder"), S::Nextcloud},
        {QStringLiteral("uploadsFolder"), S::Nextcloud},
        {QStringLiteral("mlFaces"), S::Analysis},
        {QStringLiteral("mlTags"), S::Analysis},
        {QStringLiteral("mlOcr"), S::Analysis},
        {QStringLiteral("mlCloudGps"), S::Analysis},
        {QStringLiteral("mlLargeModel"), S::Analysis},
        {QStringLiteral("analysisOnlyOnAc"), S::Analysis},
        {QStringLiteral("analysisOnlyUnmetered"), S::Analysis},
        {QStringLiteral("backgroundAnalysis"), S::Analysis},
        {QStringLiteral("analysisIntervalMinutes"), S::Analysis},
        {QStringLiteral("backupOnlyOnAc"), S::Backup},
        {QStringLiteral("backupBackground"), S::Backup},
        {QStringLiteral("backupIntervalMinutes"), S::Backup},
        {QStringLiteral("sortMode"), S::Hidden},
        {QStringLiteral("detailsStorageExpanded"), S::Hidden},
        {QStringLiteral("detailsTagsExpanded"), S::Hidden},
        {QStringLiteral("detailsExifExpanded"), S::Hidden},
        {QStringLiteral("mapLat"), S::Hidden},
        {QStringLiteral("mapLon"), S::Hidden},
        {QStringLiteral("mapZoom"), S::Hidden},
    };
    return map;
}
}

SettingsCatalog::Section SettingsCatalog::section(const QString &key)
{
    return catalog().value(key, Hidden);
}

QStringList SettingsCatalog::keysIn(Section s)
{
    QStringList out;
    for (auto it = catalog().cbegin(); it != catalog().cend(); ++it) {
        if (it.value() == s) {
            out << it.key();
        }
    }
    return out;
}

QStringList SettingsCatalog::allKeys()
{
    return catalog().keys();
}

QString SettingsCatalog::title(Section s)
{
    switch (s) {
    case Appearance:
        return i18n("Appearance");
    case Library:
        return i18n("Library");
    case Nextcloud:
        return i18n("Nextcloud");
    case Analysis:
        return i18n("Analysis");
    case Backup:
        return i18n("Backup");
    case Hidden:
        break;
    }
    return {};
}

QString SettingsCatalog::iconName(Section s)
{
    switch (s) {
    case Appearance:
        return QStringLiteral("preferences-desktop-theme");
    case Library:
        return QStringLiteral("folder-pictures");
    case Nextcloud:
        return QStringLiteral("folder-cloud");
    case Analysis:
        return QStringLiteral("system-run");
    case Backup:
        return QStringLiteral("folder-sync");
    case Hidden:
        break;
    }
    return {};
}
