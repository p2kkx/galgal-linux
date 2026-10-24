#pragma once

#include <QStringList>
#include <atomic>

struct ScanOptions {
    QStringList roots;
    bool hideHidden = true;
    QStringList excludedFolders;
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
