#pragma once

#include <QString>
#include <functional>

#include "XmpTags.h"

namespace Exiv2 {
class Image;
}

namespace ImageMetaEdit {
// Copies the file, lets `edit` change the metadata of the copy, replaces the original atomically and restores its
// times (a crash or a full disk leaves the original intact). Only formats XmpTags::supportsWriting() accepts.
// Exceptions thrown by `edit` or exiv2 turn into XmpWriteResult::Failed.
XmpWriteResult modify(const QString &path, const std::function<void(Exiv2::Image &)> &edit);
}
