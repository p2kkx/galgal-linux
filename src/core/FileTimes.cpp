#include "FileTimes.h"

#include <QFile>
#include <fcntl.h>
#include <sys/stat.h>

namespace FileTimes {

std::optional<Saved> save(const QString &path)
{
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) != 0) {
        return std::nullopt;
    }
    return Saved{st.st_atim, st.st_mtim};
}

bool restore(const QString &path, const Saved &saved)
{
    const timespec times[2] = {saved.atime, saved.mtime};
    return ::utimensat(AT_FDCWD, QFile::encodeName(path).constData(), times, 0) == 0;
}

}
