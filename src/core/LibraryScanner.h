#pragma once

#include <QList>
#include <QStringList>
#include <atomic>

#include "NextcloudClientConfig.h"

struct ScanOptions {
    QStringList roots;
    bool hideHidden = true;
    QStringList excludedFolders;
    // false: tags are not written into the files, so the database may know tags the file lacks; the file's tags are
    // then only added to the database, never used to replace it
    bool writeTagsToFiles = true;
    // Nextcloud desktop client folders: local files in them are "local + cloud" rows (source 2)
    QList<SyncFolder> syncFolders;
};

struct ScanResult {
    int added = 0, updated = 0, removed = 0, failed = 0;
};

class LibraryScanner
{
public:
    // Full delta scan: new/changed files are read, vanished ones removed. A cancelled scan removes nothing.
    ScanResult scan(const ScanOptions &options, std::atomic_bool *cancel = nullptr);
    // Delta scan of one folder (recursive) below the configured roots.
    ScanResult scanFolder(const QString &folder, const ScanOptions &options);

private:
    ScanResult scanRoots(const QStringList &roots, const ScanOptions &options, std::atomic_bool *cancel, bool protectEmptyRoot);
};
