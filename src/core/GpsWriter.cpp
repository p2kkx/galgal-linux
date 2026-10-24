#include "GpsWriter.h"

#include <cmath>
#include <exiv2/exiv2.hpp>

#include "ImageMetaEdit.h"

namespace {
// 48.5 → "48/1 30/1 0/1000" style: whole degrees, whole minutes, seconds in 1/10000
std::string dms(double value)
{
    value = std::fabs(value);
    int deg = int(value);
    double rest = (value - deg) * 60.0;
    int min = int(rest);
    long sec = std::lround((rest - min) * 60.0 * 10000.0);
    if (sec >= 600000) { // rounding carried over
        sec -= 600000;
        ++min;
    }
    if (min >= 60) {
        min -= 60;
        ++deg;
    }
    return std::to_string(deg) + "/1 " + std::to_string(min) + "/1 " + std::to_string(sec) + "/10000";
}
}

XmpWriteResult GpsWriter::set(const QString &path, double lat, double lon)
{
    if (!std::isfinite(lat) || !std::isfinite(lon) || std::fabs(lat) > 90 || std::fabs(lon) > 180) {
        return XmpWriteResult::Failed;
    }
    return ImageMetaEdit::modify(path, [&](Exiv2::Image &image) {
        Exiv2::ExifData &exif = image.exifData();
        exif["Exif.GPSInfo.GPSVersionID"] = "2 3 0 0";
        exif["Exif.GPSInfo.GPSLatitudeRef"] = lat < 0 ? "S" : "N";
        exif["Exif.GPSInfo.GPSLatitude"] = dms(lat);
        exif["Exif.GPSInfo.GPSLongitudeRef"] = lon < 0 ? "W" : "E";
        exif["Exif.GPSInfo.GPSLongitude"] = dms(lon);
    });
}
