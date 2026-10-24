#include "MetadataReader.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <cmath>
#include <exiv2/exiv2.hpp>

#include "MediaDates.h"

namespace {

std::optional<double> gpsCoordinate(const Exiv2::ExifData &exif, const char *valueKey, const char *refKey)
{
    const auto v = exif.findKey(Exiv2::ExifKey(valueKey));
    const auto ref = exif.findKey(Exiv2::ExifKey(refKey));
    if (v == exif.end() || ref == exif.end() || v->count() < 3) {
        return std::nullopt;
    }
    const double deg = v->toRational(0).first / std::max<double>(1, v->toRational(0).second);
    const double min = v->toRational(1).first / std::max<double>(1, v->toRational(1).second);
    const double sec = v->toRational(2).first / std::max<double>(1, v->toRational(2).second);
    double value = deg + min / 60.0 + sec / 3600.0;
    const std::string r = ref->toString();
    if (r == "S" || r == "W") {
        value = -value;
    }
    return value;
}

}

namespace MetadataReader {

ImageMetadata read(const QString &path)
{
    ImageMetadata m;
    try {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        if (!image) {
            return m;
        }
        image->readMetadata();
        m.width = static_cast<int>(image->pixelWidth());
        m.height = static_cast<int>(image->pixelHeight());
        const Exiv2::ExifData &exif = image->exifData();

        const auto taken = exif.findKey(Exiv2::ExifKey("Exif.Photo.DateTimeDigitized"));
        if (taken != exif.end()) {
            QString offset;
            const auto off = exif.findKey(Exiv2::ExifKey("Exif.Photo.OffsetTimeDigitized"));
            if (off != exif.end()) {
                offset = QString::fromStdString(off->toString());
            }
            m.exifTakenMs = MediaDates::fromExif(QString::fromStdString(taken->toString()), offset);
        }
        const auto orientation = exif.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
        if (orientation != exif.end()) {
            const int o = static_cast<int>(orientation->toInt64());
            m.orientation = (o >= 1 && o <= 8) ? o : 1;
        }
        if (orientation == exif.end()) {
            const Exiv2::XmpData &xmp = image->xmpData();
            const auto x = xmp.findKey(Exiv2::XmpKey("Xmp.tiff.Orientation"));
            if (x != xmp.end()) {
                const int o = static_cast<int>(x->toInt64());
                m.orientation = (o >= 1 && o <= 8) ? o : 1;
            }
        }
        m.lat = gpsCoordinate(exif, "Exif.GPSInfo.GPSLatitude", "Exif.GPSInfo.GPSLatitudeRef");
        m.lon = gpsCoordinate(exif, "Exif.GPSInfo.GPSLongitude", "Exif.GPSInfo.GPSLongitudeRef");
        if (!m.lat || !m.lon) {
            m.lat.reset();
            m.lon.reset();
        }
        for (const auto &datum : exif) {
            m.allTags.append({QString::fromStdString(datum.key()), QString::fromStdString(datum.print(&exif))});
        }
    } catch (const std::exception &) {
        // unreadable or exotic file: keep what we have
    }
    return m;
}

ImageMetadata readVideo(const QString &path)
{
    ImageMetadata m;
    QProcess p;
    p.start(QStringLiteral("ffprobe"),
            {QStringLiteral("-v"), QStringLiteral("quiet"), QStringLiteral("-print_format"), QStringLiteral("json"),
             QStringLiteral("-show_streams"), QStringLiteral("-show_format"), path});
    if (!p.waitForFinished(15000) || p.exitCode() != 0) {
        p.kill();
        return m;
    }
    const QJsonObject root = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    for (const QJsonValue &s : root.value(QStringLiteral("streams")).toArray()) {
        const QJsonObject o = s.toObject();
        if (o.value(QStringLiteral("codec_type")).toString() == QLatin1String("video")) {
            m.width = o.value(QStringLiteral("width")).toInt();
            m.height = o.value(QStringLiteral("height")).toInt();
            break;
        }
    }
    const double seconds = root.value(QStringLiteral("format")).toObject().value(QStringLiteral("duration")).toString().toDouble();
    m.durationMs = std::llround(seconds * 1000.0);
    return m;
}

}
