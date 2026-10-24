#pragma once

#include <QString>
#include <ctime>
#include <optional>

// Saves and restores access/modification time so metadata edits do not change a photo's date.
namespace FileTimes {
struct Saved {
    timespec atime;
    timespec mtime;
};
std::optional<Saved> save(const QString &path);
bool restore(const QString &path, const Saved &saved);
}
