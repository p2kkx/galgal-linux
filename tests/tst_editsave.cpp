#include <QCryptographicHash>
#include <QDateTime>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>
#include <fcntl.h>
#include <sys/stat.h>

#include "EditSaver.h"
#include "FileTimes.h"
#include "MetadataReader.h"
#include "XmpTags.h"

static QByteArray hash(const QString &p)
{
    QFile f(p);
    f.open(QIODevice::ReadOnly);
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
}

class tst_EditSave : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    // fresh directory per test
    QString dir()
    {
        const QString d = work.filePath(QString("t%1").arg(++counter));
        QDir().mkpath(d);
        return d;
    }
    static void setTimes(const QString &p)
    {
        const timespec ts[2] = {{1577836800, 111111111}, {1583020800, 222222222}}; // 2020
        QCOMPARE(utimensat(AT_FDCWD, QFile::encodeName(p).constData(), ts, 0), 0);
    }
    // 120x80 JPEG with orientation 6, taken date, GPS and a manual tag
    QString makeJpeg(const QString &d, const QString &name = "photo.jpg")
    {
        const QString p = d + "/" + name;
        QImage img(120, 80, QImage::Format_RGB32);
        img.fill(Qt::darkGreen);
        Q_ASSERT(img.save(p));
        auto image = Exiv2::ImageFactory::open(p.toStdString());
        image->readMetadata();
        Exiv2::ExifData &e = image->exifData();
        e["Exif.Image.Orientation"] = uint16_t(6);
        e["Exif.Image.Make"] = "ACME";
        e["Exif.Photo.DateTimeDigitized"] = "2023:10:05 12:34:56";
        e["Exif.Photo.PixelXDimension"] = uint32_t(120);
        e["Exif.Photo.PixelYDimension"] = uint32_t(80);
        e["Exif.GPSInfo.GPSLatitudeRef"] = "N";
        e["Exif.GPSInfo.GPSLatitude"] = "52/1 30/1 0/1";
        e["Exif.GPSInfo.GPSLongitudeRef"] = "E";
        e["Exif.GPSInfo.GPSLongitude"] = "13/1 15/1 0/1";
        QByteArray thumb;
        QBuffer buffer(&thumb);
        buffer.open(QIODevice::WriteOnly);
        QImage(16, 10, QImage::Format_RGB32).save(&buffer, "JPEG");
        Exiv2::ExifThumb(e).setJpegThumbnail(reinterpret_cast<const Exiv2::byte *>(thumb.constData()), static_cast<size_t>(thumb.size()));
        image->writeMetadata();
        Q_ASSERT(XmpTags::writeManual(p, {"Oma"}, "1.0") == XmpWriteResult::Ok);
        setTimes(p);
        return p;
    }
    static QImage edited(int w = 40, int h = 30)
    {
        QImage img(w, h, QImage::Format_RGB32);
        img.fill(QColor(200, 30, 30));
        return img;
    }

private Q_SLOTS:
    void replaceKeepsExifGpsXmpAndMtime()
    {
        const QString p = makeJpeg(dir());
        const ImageMetadata before = MetadataReader::read(p);
        {
            auto src = Exiv2::ImageFactory::open(p.toStdString());
            src->readMetadata();
            QVERIFY(Exiv2::ExifThumbC(src->exifData()).copy().size() > 0); // the source really has a thumbnail
        }
        const auto timesBefore = *FileTimes::save(p);
        const SaveResult r = saveEdited(p, edited(), SaveMode::ReplaceOriginal);
        QCOMPARE(r.status, SaveResult::Ok);
        QCOMPARE(r.path, p);
        const ImageMetadata after = MetadataReader::read(p);
        QCOMPARE(after.exifTakenMs, before.exifTakenMs);
        QVERIFY(after.exifTakenMs.has_value());
        QVERIFY(after.lat && after.lon);
        QVERIFY(qAbs(*after.lat - 52.5) < 0.001);
        QVERIFY(qAbs(*after.lon - 13.25) < 0.001);
        QCOMPARE(after.orientation, 1);
        QCOMPARE(after.width, 40);
        QCOMPARE(after.height, 30);
        QCOMPARE(XmpTags::manualTags(XmpTags::read(p)), QStringList{"Oma"});
        auto image = Exiv2::ImageFactory::open(p.toStdString());
        image->readMetadata();
        QCOMPARE(QString::fromStdString(image->exifData()["Exif.Image.Make"].toString()), QString("ACME"));
        QCOMPARE(image->exifData()["Exif.Photo.PixelXDimension"].toInt64(), 40);
        QCOMPARE(image->exifData()["Exif.Photo.PixelYDimension"].toInt64(), 30);
        QCOMPARE(Exiv2::ExifThumbC(image->exifData()).copy().size(), size_t(0)); // an old thumbnail would show the unedited picture
        const auto timesAfter = *FileTimes::save(p);
        QCOMPARE(timesAfter.mtime.tv_sec, timesBefore.mtime.tv_sec);
        QCOMPARE(timesAfter.mtime.tv_nsec, timesBefore.mtime.tv_nsec);
        QCOMPARE(timesAfter.atime.tv_sec, timesBefore.atime.tv_sec);
        QCOMPARE(timesAfter.atime.tv_nsec, timesBefore.atime.tv_nsec);
        QCOMPARE(QImage(p).size(), QSize(40, 30));
        QVERIFY(QDir(QFileInfo(p).path()).entryList(QDir::Files | QDir::Hidden).size() == 1); // no temp leftovers
    }
    void copyNamingAndTimes()
    {
        const QString d = dir();
        const QString p = makeJpeg(d);
        const QByteArray original = hash(p);
        const SaveResult a = saveEdited(p, edited(), SaveMode::SaveCopy);
        QCOMPARE(a.status, SaveResult::Ok);
        QCOMPARE(a.path, d + "/photo_edit.jpg");
        const SaveResult b = saveEdited(p, edited(), SaveMode::SaveCopy);
        QCOMPARE(b.path, d + "/photo_edit2.jpg");
        const SaveResult c = saveEdited(p, edited(), SaveMode::SaveCopy);
        QCOMPARE(c.path, d + "/photo_edit3.jpg");
        QCOMPARE(hash(p), original);
        // the copy is a new file (modified now) but keeps the taken date
        QVERIFY(qAbs(QFileInfo(a.path).lastModified().secsTo(QDateTime::currentDateTime())) < 60);
        QCOMPARE(MetadataReader::read(a.path).exifTakenMs, MetadataReader::read(p).exifTakenMs);
        QCOMPARE(MetadataReader::read(a.path).orientation, 1);
        QCOMPARE(XmpTags::manualTags(XmpTags::read(a.path)), QStringList{"Oma"});
    }
    void heicReplaceUnsupportedCopyBecomesJpeg()
    {
        const QString d = dir();
        const QString p = d + "/pic.heic";
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("fake heic data");
        f.close();
        const QByteArray original = hash(p);
        QCOMPARE(saveEdited(p, edited(), SaveMode::ReplaceOriginal).status, SaveResult::Unsupported);
        QCOMPARE(hash(p), original);
        const SaveResult r = saveEdited(p, edited(), SaveMode::SaveCopy);
        QCOMPARE(r.status, SaveResult::Ok);
        QCOMPARE(r.path, d + "/pic_edit.jpg");
        QCOMPARE(QImage(r.path).size(), QSize(40, 30));
    }
    void readOnlyReplaceFails()
    {
        const QString p = makeJpeg(dir());
        QVERIFY(QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        const QByteArray original = hash(p);
        QCOMPARE(saveEdited(p, edited(), SaveMode::ReplaceOriginal).status, SaveResult::ReadOnly);
        QCOMPARE(hash(p), original);
    }
    void failedWriteLeavesOriginal()
    {
        const QString d = dir();
        const QString p = makeJpeg(d);
        const QByteArray original = hash(p);
        QVERIFY(QFile::setPermissions(d, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const SaveResult r = saveEdited(p, edited(), SaveMode::ReplaceOriginal);
        const SaveResult c = saveEdited(p, edited(), SaveMode::SaveCopy);
        QVERIFY(QFile::setPermissions(d, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        QCOMPARE(r.status, SaveResult::Failed);
        QVERIFY(!r.error.isEmpty());
        QCOMPARE(c.status, SaveResult::Failed);
        QCOMPARE(hash(p), original);
        QCOMPARE(QDir(d).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"photo.jpg"});
    }
    void failedMetadataLeavesOriginal()
    {
        const QString d = dir();
        const QString p = d + "/broken.jpg"; // not a decodable file: nothing to preserve, nothing to replace
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("garbage");
        f.close();
        const QByteArray original = hash(p);
        QCOMPARE(saveEdited(p, edited(), SaveMode::ReplaceOriginal).status, SaveResult::Failed);
        QCOMPARE(hash(p), original);
        QCOMPARE(QDir(d).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{"broken.jpg"});
    }
    void pngWithAlphaKeepsAlpha()
    {
        const QString d = dir();
        const QString p = d + "/a.png";
        QImage src(30, 20, QImage::Format_ARGB32);
        src.fill(QColor(0, 0, 255, 255));
        QVERIFY(src.save(p));
        QImage out(25, 15, QImage::Format_ARGB32);
        out.fill(QColor(255, 0, 0, 90));
        QCOMPARE(saveEdited(p, out, SaveMode::ReplaceOriginal).status, SaveResult::Ok);
        const QImage back(p);
        QCOMPARE(back.size(), QSize(25, 15));
        QVERIFY(back.hasAlphaChannel());
        QCOMPARE(qAlpha(back.pixel(3, 3)), 90);
    }
    void tiffAndWebpRoundTrip()
    {
        const QString d = dir();
        for (const char *name : {"x.tif", "x.webp"}) {
            const QString p = d + "/" + name;
            QVERIFY(edited(60, 40).save(p));
            QCOMPARE(XmpTags::writeManual(p, {"Tag"}, "1"), XmpWriteResult::Ok);
            QCOMPARE(saveEdited(p, edited(30, 20), SaveMode::ReplaceOriginal).status, SaveResult::Ok);
            QCOMPARE(QImage(p).size(), QSize(30, 20));
            QCOMPARE(XmpTags::manualTags(XmpTags::read(p)), QStringList{"Tag"});
        }
    }
};

QTEST_GUILESS_MAIN(tst_EditSave)
#include "tst_editsave.moc"
