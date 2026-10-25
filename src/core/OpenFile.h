#pragma once

#include <QString>
#include <QStringList>

// "Open with galgal": command line arguments to files, and how a file gets into the viewer.
namespace OpenFile {
// Absolute paths of the arguments that are existing photo or video files: file:// URLs are decoded, relative paths
// resolved against `cwd`; options (--x), folders, missing files and other types are dropped.
QStringList resolveArguments(const QStringList &args, const QString &cwd);

struct Opened {
    qint64 mediaId = 0;
    bool known = false; // a picture of the library: the viewer browses its folder
    QString folder;
    QString error;
};
// Known files: their row. Unknown files: a temporary row (never listed, see MediaFilter::onlyId) that replaces the
// previous temporary one. Empty/broken files still open, the viewer reports what it cannot show.
Opened prepare(const QString &path);
void clearExternal();
}
