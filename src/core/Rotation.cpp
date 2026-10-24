#include "Rotation.h"

#include <QFileInfo>
#include <exiv2/exiv2.hpp>

#include "FileTimes.h"

namespace {

enum class Store { Exif, Xmp, None };

Store storeFor(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QLatin1String("jpg") || s == QLatin1String("jpeg") || s == QLatin1String("tif") || s == QLatin1String("tiff")) {
        return Store::Exif;
    }
    if (s == QLatin1String("png") || s == QLatin1String("webp")) {
        return Store::Xmp;
    }
    return Store::None;
}

}

int rotatedOrientation(int orientation, bool clockwise)
{
    static constexpr int cw[9] = {6, 6, 7, 8, 5, 2, 3, 4, 1}; // index = current orientation (0 = invalid)
    int o = (orientation >= 1 && orientation <= 8) ? orientation : 1;
    const int steps = clockwise ? 1 : 3;
    for (int i = 0; i < steps; ++i) {
        o = cw[o];
    }
    return o;
}

RotateResult rotate(const QString &path, bool clockwise, int *newOrientation)
{
    const Store store = storeFor(QFileInfo(path).suffix());
    if (store == Store::None) {
        return RotateResult::Unsupported;
    }
    if (!QFileInfo(path).isWritable()) {
        return RotateResult::ReadOnly;
    }
    const auto times = FileTimes::save(path);
    if (!times) {
        return RotateResult::Failed;
    }
    try {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        int current = 1;
        int next = 1;
        if (store == Store::Exif) {
            Exiv2::ExifData &exif = image->exifData();
            const auto it = exif.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
            current = it != exif.end() ? static_cast<int>(it->toInt64()) : 1;
            next = rotatedOrientation(current, clockwise);
            exif["Exif.Image.Orientation"] = static_cast<uint16_t>(next);
        } else {
            Exiv2::XmpData &xmp = image->xmpData();
            const auto it = xmp.findKey(Exiv2::XmpKey("Xmp.tiff.Orientation"));
            current = it != xmp.end() ? static_cast<int>(it->toInt64()) : 1;
            next = rotatedOrientation(current, clockwise);
            xmp["Xmp.tiff.Orientation"] = next;
        }
        image->writeMetadata();
        FileTimes::restore(path, *times);
        if (newOrientation) {
            *newOrientation = next;
        }
        return RotateResult::Ok;
    } catch (const std::exception &) {
        FileTimes::restore(path, *times);
        return RotateResult::Failed;
    }
}
