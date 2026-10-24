#include <QTest>
#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <exiv2/exiv2.hpp>

#include "FileTimes.h"
#include "MetadataReader.h"
#include "Rotation.h"

class tst_Rotation : public QObject
{
    Q_OBJECT
    QTemporaryDir work;

    QString makeImage(const QString &name)
    {
        const QString p = work.filePath(name);
        QImage img(60, 40, QImage::Format_RGB32);
        img.fill(Qt::red);
        Q_ASSERT(img.save(p));
        return p;
    }
    static QByteArray hash(const QString &p)
    {
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
    }

private Q_SLOTS:
    void rotateCycles()
    {
        const QString p = makeImage("a.jpg");
        QList<int> seen;
        for (int i = 0; i < 4; ++i) {
            int o = 0;
            QCOMPARE(rotate(p, true, &o), RotateResult::Ok);
            QCOMPARE(MetadataReader::read(p).orientation, o);
            seen << o;
        }
        QCOMPARE(seen, (QList<int>{6, 3, 8, 1}));
        int o = 0;
        QCOMPARE(rotate(p, false, &o), RotateResult::Ok);
        QCOMPARE(o, 8);
        QVERIFY(!QImage(p).isNull());
    }

    void mirroredOrientationsRotateToo()
    {
        QCOMPARE(rotatedOrientation(2, true), 7);
        QCOMPARE(rotatedOrientation(7, true), 4);
        QCOMPARE(rotatedOrientation(4, true), 5);
        QCOMPARE(rotatedOrientation(5, true), 2);
        QCOMPARE(rotatedOrientation(2, false), 5);
        QCOMPARE(rotatedOrientation(0, true), 6); // invalid counts as 1
    }

    void mtimePreserved()
    {
        const QString p = makeImage("b.jpg");
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(QDateTime(QDate(2020, 5, 17), QTime(9, 8, 7, 123)), QFileDevice::FileModificationTime));
        f.close();
        const auto before = FileTimes::save(p);
        QVERIFY(before);
        int o = 0;
        QCOMPARE(rotate(p, true, &o), RotateResult::Ok);
        const auto after = FileTimes::save(p);
        QVERIFY(after);
        QCOMPARE(after->mtime.tv_sec, before->mtime.tv_sec);
        QCOMPARE(after->mtime.tv_nsec, before->mtime.tv_nsec);
        QCOMPARE(after->atime.tv_sec, before->atime.tv_sec);
    }

    void pngUsesXmpOrientation()
    {
        const QString p = makeImage("c.png");
        int o = 0;
        QCOMPARE(rotate(p, true, &o), RotateResult::Ok);
        QCOMPARE(o, 6);
        auto image = Exiv2::ImageFactory::open(p.toStdString());
        image->readMetadata();
        QVERIFY(image->xmpData().findKey(Exiv2::XmpKey("Xmp.tiff.Orientation")) != image->xmpData().end());
        QCOMPARE(MetadataReader::read(p).orientation, 6);
        QVERIFY(!QImage(p).isNull());
        QCOMPARE(rotate(p, true, &o), RotateResult::Ok);
        QCOMPARE(o, 3);
    }

    void readOnlyAndUnsupported()
    {
        const QString p = makeImage("d.jpg");
        QVERIFY(QFile::setPermissions(p, QFileDevice::ReadOwner));
        const QByteArray h = hash(p);
        const auto times = FileTimes::save(p);
        int o = 99;
        QCOMPARE(rotate(p, true, &o), RotateResult::ReadOnly);
        QCOMPARE(hash(p), h);
        QCOMPARE(FileTimes::save(p)->mtime.tv_nsec, times->mtime.tv_nsec);
        QCOMPARE(o, 99);
        QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

        for (const char *name : {"x.heic", "x.avif", "x.gif", "x.mp4"}) {
            QFile f(work.filePath(QString::fromLatin1(name)));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("not really");
            f.close();
            QCOMPARE(rotate(f.fileName(), true, &o), RotateResult::Unsupported);
        }
    }

    void brokenJpegFails()
    {
        QFile f(work.filePath("broken.jpg"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("garbage");
        f.close();
        const QByteArray h = hash(f.fileName());
        int o = 0;
        QCOMPARE(rotate(f.fileName(), true, &o), RotateResult::Failed);
        QCOMPARE(hash(f.fileName()), h);
    }
};

QTEST_GUILESS_MAIN(tst_Rotation)
#include "tst_rotation.moc"
