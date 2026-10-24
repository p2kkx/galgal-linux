#include "EditSaver.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QPainter>
#include <QSet>
#include <cerrno>
#include <cstdio>
#include <exiv2/exiv2.hpp>
#include <unistd.h>

#include "FileTimes.h"

namespace {

enum class Format { Jpeg, Png, Webp, Tiff, None };

Format formatFor(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QLatin1String("jpg") || s == QLatin1String("jpeg")) {
        return Format::Jpeg;
    }
    if (s == QLatin1String("png")) {
        return Format::Png;
    }
    if (s == QLatin1String("webp")) {
        return Format::Webp;
    }
    if (s == QLatin1String("tif") || s == QLatin1String("tiff")) {
        return Format::Tiff;
    }
    return Format::None;
}

QByteArray writerName(Format f)
{
    switch (f) {
    case Format::Jpeg:
        return "jpeg";
    case Format::Png:
        return "png";
    case Format::Webp:
        return "webp";
    case Format::Tiff:
        return "tiff";
    case Format::None:
        break;
    }
    return {};
}

SaveResult failed(const QString &message)
{
    return {SaveResult::Failed, {}, message};
}

bool writePixels(const QString &path, const QImage &image, Format format, QString *error)
{
    QImage out = image;
    if (format == Format::Jpeg && out.hasAlphaChannel()) {
        QImage flat(out.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        QPainter p(&flat);
        p.drawImage(0, 0, out);
        p.end();
        out = flat;
    }
    QImageWriter writer(path, writerName(format));
    if (format == Format::Jpeg || format == Format::Webp) {
        writer.setQuality(95);
    }
    if (!writer.write(out)) {
        *error = writer.errorString();
        return false;
    }
    return true;
}

// Structure of the original's image data that must not be copied into a different file.
bool isStructural(const Exiv2::Exifdatum &d)
{
    static const QSet<QString> imageTags{
        QStringLiteral("ImageWidth"), QStringLiteral("ImageLength"), QStringLiteral("BitsPerSample"), QStringLiteral("Compression"),
        QStringLiteral("PhotometricInterpretation"), QStringLiteral("StripOffsets"), QStringLiteral("SamplesPerPixel"),
        QStringLiteral("RowsPerStrip"), QStringLiteral("StripByteCounts"), QStringLiteral("PlanarConfiguration"),
        QStringLiteral("TileWidth"), QStringLiteral("TileLength"), QStringLiteral("TileOffsets"), QStringLiteral("TileByteCounts"),
        QStringLiteral("JPEGInterchangeFormat"), QStringLiteral("JPEGInterchangeFormatLength"), QStringLiteral("ExifTag"),
        QStringLiteral("GPSTag"), QStringLiteral("InteroperabilityTag"), QStringLiteral("SubIFDs"), QStringLiteral("NewSubfileType"),
        QStringLiteral("FillOrder"), QStringLiteral("Predictor"), QStringLiteral("ExtraSamples"), QStringLiteral("SampleFormat"),
        QStringLiteral("ColorMap"), QStringLiteral("XMLPacket"), QStringLiteral("IPTCNAA"), QStringLiteral("InterColorProfile"),
        QStringLiteral("ImageResources"),
    };
    const QString group = QString::fromStdString(d.groupName());
    return group == QLatin1String("Thumbnail") || (group == QLatin1String("Image") && imageTags.contains(QString::fromStdString(d.tagName())));
}

// Throws Exiv2::Error
void copyMetadata(const QString &fromPath, const QString &toPath, const QSize &size)
{
    auto from = Exiv2::ImageFactory::open(fromPath.toStdString());
    from->readMetadata();
    auto to = Exiv2::ImageFactory::open(toPath.toStdString());
    to->readMetadata();

    Exiv2::ExifData exif;
    for (const Exiv2::Exifdatum &d : from->exifData()) {
        if (!isStructural(d)) {
            exif.add(d);
        }
    }
    const auto set = [&exif](const char *key, uint32_t value, bool shortValue) {
        const auto it = exif.findKey(Exiv2::ExifKey(key));
        if (it != exif.end()) {
            if (shortValue) {
                *it = static_cast<uint16_t>(value);
            } else {
                *it = value;
            }
        }
    };
    set("Exif.Image.Orientation", 1, true);
    set("Exif.Photo.PixelXDimension", uint32_t(size.width()), false);
    set("Exif.Photo.PixelYDimension", uint32_t(size.height()), false);
    to->setExifData(exif);
    to->setIptcData(from->iptcData());

    Exiv2::XmpData xmp = from->xmpData();
    for (const auto &[key, value] : {std::pair{"Xmp.tiff.Orientation", 1}, std::pair{"Xmp.exif.PixelXDimension", size.width()},
                                     std::pair{"Xmp.exif.PixelYDimension", size.height()}}) {
        const auto it = xmp.findKey(Exiv2::XmpKey(key));
        if (it != xmp.end()) {
            *it = value;
        }
    }
    to->setXmpData(xmp);

    if (from->iccProfileDefined()) {
        try {
            Exiv2::DataBuf icc(from->iccProfile().c_data(), from->iccProfile().size());
            to->setIccProfile(std::move(icc), false);
        } catch (const Exiv2::Error &) {
            // formats without ICC support simply go without
        }
    }
    to->writeMetadata();
}

}

SaveResult saveEdited(const QString &originalPath, const QImage &edited, SaveMode mode)
{
    const QFileInfo info(originalPath);
    if (!info.exists() || edited.isNull()) {
        return failed(QStringLiteral("Original or edited image missing"));
    }
    Format format = formatFor(info.suffix());
    QString ext = info.suffix();
    if (format == Format::None) {
        if (mode == SaveMode::ReplaceOriginal) {
            return {SaveResult::Unsupported, {}, {}};
        }
        format = Format::Jpeg;
        ext = QStringLiteral("jpg");
    }
    if (mode == SaveMode::ReplaceOriginal && !info.isWritable()) {
        return {SaveResult::ReadOnly, {}, {}};
    }

    const QString dir = info.absolutePath();
    const QString tmp = dir + QStringLiteral("/.") + info.completeBaseName() + QStringLiteral(".galgal-tmp.") + ext;
    const auto cleanup = [&tmp] { QFile::remove(tmp); };

    QString error;
    if (!writePixels(tmp, edited, format, &error)) {
        cleanup();
        return failed(error);
    }
    try {
        copyMetadata(originalPath, tmp, edited.size());
    } catch (const Exiv2::Error &e) {
        if (mode == SaveMode::ReplaceOriginal) {
            cleanup();
            return failed(QStringLiteral("Metadata of the original could not be carried over: %1").arg(QString::fromUtf8(e.what())));
        }
        // a copy is still worth having without metadata: start over with the plain picture
        cleanup();
        if (!writePixels(tmp, edited, format, &error)) {
            cleanup();
            return failed(error);
        }
    }

    if (mode == SaveMode::ReplaceOriginal) {
        const QString target = info.canonicalFilePath(); // a symlink is replaced by content, not by a file
        const auto times = FileTimes::save(target);
        QFile::setPermissions(tmp, QFile::permissions(target));
        if (std::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(target).constData()) != 0) {
            const QString reason = QString::fromLocal8Bit(std::strerror(errno));
            cleanup();
            return failed(reason);
        }
        if (times) {
            FileTimes::restore(target, *times);
        }
        return {SaveResult::Ok, originalPath, {}};
    }

    for (int n = 1; n < 10000; ++n) {
        const QString name = info.completeBaseName() + QStringLiteral("_edit") + (n > 1 ? QString::number(n) : QString()) + QLatin1Char('.') + ext;
        const QString path = dir + QLatin1Char('/') + name;
        if (QFileInfo::exists(path)) {
            continue;
        }
        // link() never replaces an existing file, so a concurrent writer cannot be overwritten
        if (::link(QFile::encodeName(tmp).constData(), QFile::encodeName(path).constData()) == 0) {
            cleanup();
            return {SaveResult::Ok, path, {}};
        }
        if (errno == EEXIST) {
            continue;
        }
        if (QFile::rename(tmp, path)) { // file systems without hard links
            return {SaveResult::Ok, path, {}};
        }
        break;
    }
    cleanup();
    return failed(QStringLiteral("Could not create the copy"));
}
