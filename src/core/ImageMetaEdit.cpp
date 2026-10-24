#include "ImageMetaEdit.h"

#include <QFile>
#include <QFileInfo>
#include <cstdio>
#include <exiv2/exiv2.hpp>

#include "FileTimes.h"
#include "XmpTags.h"

// Copy, let `edit` change the metadata of the copy, replace the original atomically, restore the file times.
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
    const auto times = FileTimes::save(target);
    if (!times) {
        return XmpWriteResult::Failed;
    }
    const QString tmp = targetInfo.absolutePath() + QStringLiteral("/.") + targetInfo.completeBaseName() + QStringLiteral(".galgal-xmp.")
        + targetInfo.suffix();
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

