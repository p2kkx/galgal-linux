#pragma once

#include <QList>
#include <QPair>
#include <QString>

#include "MediaRepository.h"

struct FolderInfo {
    QString path, name;
    int count = 0;          // media directly in this folder
    qint64 coverMediaId = 0; // newest medium of the folder
};

class FolderRepository
{
public:
    // Folders that directly contain media (matching the filter), sorted by name ignoring case.
    QList<FolderInfo> folders(const MediaFilter &filter = {}) const;
    // Media in the folder and everything below it (exclusions ignored).
    int countRecursive(const QString &path) const;
    // Every folder with media and its direct count, exclusions ignored.
    QList<QPair<QString, int>> folderCounts() const;
    // The folder named DCIM/Camera with the most media, empty if there is none.
    QString guessCameraFolder() const;
};
