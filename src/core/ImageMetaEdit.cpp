#include "ImageMetaEdit.h"

#include <QFile>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <atomic>
#include <memory>
#include <QFileInfo>
#include <cstdio>
#include <exiv2/exiv2.hpp>

#include "FileTimes.h"
#include "XmpTags.h"

// Copy, let `edit` change the metadata of the copy, replace the original atomically, restore the file times.
namespace {
// One writer per file at a time (queue, "write now", GPS run on different threads): a second one would copy the original
// before the first one's result replaced it and then overwrite that result.
std::shared_ptr<QMutex> lockFor(const QString &path)
{
    static QMutex mapLock;
    static QHash<QString, std::weak_ptr<QMutex>> locks;
    QMutexLocker guard(&mapLock);
    if (auto existing = locks.value(path).lock()) {
        return existing;
    }
    auto fresh = std::make_shared<QMutex>();
    locks.insert(path, fresh);
    if (locks.size() > 256) { // drop entries nobody holds any more
        for (auto it = locks.begin(); it != locks.end();) {
            it = it->expired() ? locks.erase(it) : std::next(it);
        }
    }
    return fresh;
}
}

XmpWriteResult ImageMetaEdit::modify(const QString &path, const std::function<void(Exiv2::Image &)> &edit)
{
    if (!XmpTags::supportsWriting(path)) {
        return XmpWriteResult::Unsupported;
    }
    const QFileInfo info(path);
    if (!info.exists()) {
        return XmpWriteResult::Failed;
    }
    const QString target = info.canonicalFilePath(); // a symlink is replaced by content, not by a file
    const QFileInfo targetInfo(target);
    if (!targetInfo.isWritable() || !QFileInfo(targetInfo.absolutePath()).isWritable()) {
        return XmpWriteResult::ReadOnly;
    }
    static std::atomic_int counter{0};
    const auto fileLock = lockFor(target);
    QMutexLocker serialised(fileLock.get());
    const auto times = FileTimes::save(target);
    if (!times) {
        return XmpWriteResult::Failed;
    }
    const QString tmp = targetInfo.absolutePath() + QStringLiteral("/.") + targetInfo.completeBaseName() + QStringLiteral(".galgal-xmp.")
        + QString::number(++counter) + QLatin1Char('.') + targetInfo.suffix();
    QFile::remove(tmp);
    if (!QFile::copy(target, tmp)) {
        return XmpWriteResult::Failed;
    }
    try {
        auto image = Exiv2::ImageFactory::open(tmp.toStdString());
        image->readMetadata();
        edit(*image);
        image->writeMetadata();
    } catch (const std::exception &) {
        QFile::remove(tmp);
        return XmpWriteResult::Failed;
    }
    QFile::setPermissions(tmp, QFile::permissions(target));
    if (std::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(target).constData()) != 0) {
        QFile::remove(tmp);
        return XmpWriteResult::Failed;
    }
    FileTimes::restore(target, *times);
    return XmpWriteResult::Ok;
}

