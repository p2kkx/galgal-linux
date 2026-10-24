#pragma once

#include <QString>

#include "XmpTags.h"

namespace GpsWriter {
// Writes Exif.GPSInfo.* (reference letters plus degree/minute/second rationals); other EXIF and the file times stay.
// Failed for invalid coordinates (NaN, |lat| > 90, |lon| > 180) and unreadable files.
XmpWriteResult set(const QString &path, double lat, double lon);
}
