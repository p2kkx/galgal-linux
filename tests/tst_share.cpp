#include <QImage>
#include <QLibraryInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "GpsWriter.h"
#include "MediaRepository.h"
#include "ShareController.h"
#include "XmpTags.h"

class tst_Share : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    qint64 addJpeg(const QString &name, int source = 0, bool create = true)
    {
        const QString p = work.filePath(name);
        if (create) {
            QImage img(40, 30, QImage::Format_RGB32);
            img.fill(Qt::green);
            img.save(p, "JPEG");
        }
        MediaRecord r;
        r.path = source == 1 ? "nextcloud:/P/" + name : p;
        r.folder = source == 1 ? "nextcloud:/P" : work.path();
        r.name = name;
        r.size = 100;
        r.mtimeMs = 1000;
        r.type = MediaType::Photo;
        r.source = source;
        return MediaRepository().upsert(r);
    }
    QVariantMap prepare(ShareController &c, const QList<qint64> &ids)
    {
        QSignalSpy spy(&c, &ShareController::prepared);
        c.prepare(ids);
        if (spy.isEmpty()) {
            spy.wait(5000);
        }
        return spy.isEmpty() ? QVariantMap() : spy[0][0].toMap();
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("s%1.db").arg(++counter)))); }

    void onlyExistingLocalFilesAreShared()
    {
        const qint64 a = addJpeg("a.jpg");
        const qint64 gone = addJpeg("gone.jpg", 0, false);
        const qint64 cloud = addJpeg("c.jpg", 1);
        ShareController c(nullptr);
        const QVariantMap r = prepare(c, {a, gone, cloud, 999999});
        QCOMPARE(r["urls"].toStringList().size(), 1);
        QVERIFY(r["urls"].toStringList()[0].startsWith("file://"));
        QVERIFY(r["urls"].toStringList()[0].endsWith("/a.jpg"));
        QCOMPARE(r["missing"].toInt(), 3); // a vanished file, a cloud picture without a provider, an unknown id
        QCOMPARE(r["mimeType"].toString(), QString("image/jpeg"));
    }
    void mixedTypesGiveAGenericMime()
    {
        const qint64 a = addJpeg("a.jpg");
        const QString png = work.filePath("b.png");
        QImage(10, 10, QImage::Format_RGB32).save(png, "PNG");
        MediaRecord r;
        r.path = png;
        r.folder = work.path();
        r.name = "b.png";
        r.type = MediaType::Photo;
        const qint64 b = MediaRepository().upsert(r);
        ShareController c(nullptr);
        QCOMPARE(prepare(c, {a, b})["mimeType"].toString(), QString("image/*"));
    }
    void metadataWarningFollowsTheFileContent()
    {
        const qint64 plain = addJpeg("plain.jpg");
        const qint64 tagged = addJpeg("tagged.jpg");
        const qint64 located = addJpeg("located.jpg");
        QCOMPARE(XmpTags::writeManual(work.filePath("tagged.jpg"), {"Oma"}, "1"), XmpWriteResult::Ok);
        QCOMPARE(GpsWriter::set(work.filePath("located.jpg"), 48.5, 9.25), XmpWriteResult::Ok);
        ShareController c(nullptr);
        QCOMPARE(prepare(c, {plain})["hasMetadata"].toBool(), false);
        QCOMPARE(prepare(c, {tagged})["hasMetadata"].toBool(), true);
        QCOMPARE(prepare(c, {located})["hasMetadata"].toBool(), true);
        QCOMPARE(prepare(c, {plain, tagged})["hasMetadata"].toBool(), true);
    }
    void cloudPicturesAreDownloadedFirst()
    {
        const qint64 cloud = addJpeg("c.jpg", 1);
        const QString downloaded = work.filePath("downloaded.jpg");
        QImage(20, 20, QImage::Format_RGB32).save(downloaded, "JPEG");
        ShareController c([&](const MediaRecord &row) -> std::optional<QString> { return row.id == cloud ? std::optional<QString>(downloaded) : std::nullopt; });
        const QVariantMap r = prepare(c, {cloud});
        QCOMPARE(r["urls"].toStringList().size(), 1);
        QVERIFY(r["urls"].toStringList()[0].endsWith("/downloaded.jpg"));
        QCOMPARE(r["missing"].toInt(), 0);
    }
    void sharingNothingDoesNothing()
    {
        ShareController c(nullptr);
        const QVariantMap r = prepare(c, {});
        QCOMPARE(r["urls"].toStringList().size(), 0);
        QCOMPARE(r["missing"].toInt(), 0);
    }
    void purposeAvailabilityMatchesTheInstalledModule()
    {
        const bool there = QFile::exists(QLibraryInfo::path(QLibraryInfo::QmlImportsPath) + "/org/kde/purpose/qmldir");
        QCOMPARE(ShareController::purposeAvailable(), there);
    }
};

QTEST_GUILESS_MAIN(tst_Share)
#include "tst_share.moc"
