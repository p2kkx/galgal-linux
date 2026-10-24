#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <exiv2/exiv2.hpp>

#include <KLocalizedString>

#include "AnalysisController.h"
#include "AnalysisExport.h"
#include "AnalysisLock.h"
#include "AnalysisLog.h"
#include "Database.h"
#include "FaceRepository.h"
#include "LogModel.h"
#include "MediaRepository.h"
#include "PersonsModel.h"
#include "TagRepository.h"
#include "XmpTags.h"

class tst_AnalysisController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    FaceRepository faces;

    qint64 addJpeg(const QString &name, int source = 0)
    {
        const QString p = work.filePath(name);
        QImage img(200, 100, QImage::Format_RGB32);
        img.fill(Qt::gray);
        img.save(p, "JPEG");
        MediaRecord r;
        r.path = p;
        r.folder = work.path();
        r.name = name;
        r.size = QFileInfo(p).size();
        r.mtimeMs = 1000;
        r.type = MediaType::Photo;
        r.source = source;
        return MediaRepository().upsert(r);
    }
    qint64 addFile(const QString &name, const QByteArray &content)
    {
        const QString p = work.filePath(name);
        QFile f(p);
        f.open(QIODevice::WriteOnly);
        f.write(content);
        f.close();
        MediaRecord r;
        r.path = p;
        r.folder = work.path();
        r.name = name;
        r.size = content.size();
        r.mtimeMs = 1000;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    qint64 personOn(qint64 media, const QString &name, const QRectF &box = QRectF(0.3, 0.2, 0.2, 0.3))
    {
        const qint64 p = faces.createPerson("v1");
        FaceRecord f;
        f.box = box;
        f.confidence = 0.9;
        f.embedding = QByteArray(4, 'x');
        f.version = "v1";
        faces.assignFace(faces.addFaces(media, {f})[0], p);
        if (!name.isEmpty()) {
            faces.rename(p, name);
        }
        return p;
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("a%1.db").arg(++counter)))); }

    void writeNowCountsAndSkipsUnsupportedFormats()
    {
        const qint64 jpg = addJpeg("a.jpg");
        const qint64 gif = addFile("b.gif", "GIF89a");     // cannot carry XMP
        const qint64 cloud = addJpeg("c.jpg", 1);           // cloud-only rows have no local file to write
        const qint64 plain = addJpeg("d.jpg");              // nothing to write
        int who = 0;
        for (const qint64 id : {jpg, gif, cloud}) {
            MediaTag t;
            t.name = "dog";
            t.source = TagSource::Auto;
            t.confidence = 0.8;
            t.appVersion = "net";
            TagRepository().replaceAuto(id, {t});
            personOn(id, who++ == 0 ? "Oma" : QString("Person %1").arg(who)); // names must differ: equal ones would ask to merge
        }
        Q_UNUSED(plain);
        const auto c = AnalysisExport::writeNow(true, true);
        QCOMPARE(c.written, 2);  // tags and face name of a.jpg
        QCOMPARE(c.skipped, 2);  // b.gif (unsupported), once per kind
        QCOMPARE(c.failed, 0);
        const auto x = XmpTags::read(work.filePath("a.jpg"));
        QVERIFY(x.faceNames.contains("Oma"));
        QCOMPARE(x.galgalTags.size(), 1);
        QVERIFY(x.galgalTags[0].confidence.has_value());
        // unnamed persons are not written
        const qint64 anon = addJpeg("e.jpg");
        personOn(anon, "");
        QCOMPARE(AnalysisExport::writeNow(false, true).written, 1); // only a.jpg again
        QVERIFY(XmpTags::read(work.filePath("e.jpg")).faceNames.isEmpty());
        QCOMPARE(AnalysisExport::writeNow(false, false).written, 0);
    }
    void writeNowReportsReadOnlyFolderAsFailed()
    {
        const qint64 id = addJpeg("ro.jpg");
        personOn(id, "Oma");
        QFile::setPermissions(work.path(), QFile::ReadOwner | QFile::ExeOwner);
        const auto c = AnalysisExport::writeNow(false, true);
        QFile::setPermissions(work.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(c.failed, 1);
        QCOMPARE(c.written, 0);
    }
    void renameToExistingNameSignalsMerge()
    {
        const qint64 m = addJpeg("a.jpg");
        const qint64 a = personOn(m, "Oma");
        const qint64 b = personOn(addJpeg("b.jpg"), "");
        AnalysisController c(work.path());
        QSignalSpy merge(&c, &AnalysisController::mergeRequested);
        QSignalSpy changed(&c, &AnalysisController::personsChanged);
        QVERIFY(c.renamePerson(b, "oma"));
        QCOMPARE(merge.size(), 1);
        QCOMPARE(merge[0][0].toLongLong(), b);
        QCOMPARE(merge[0][1].toLongLong(), a);
        QCOMPARE(merge[0][2].toString(), QString("oma"));
        QVERIFY(faces.person(b)->name.isEmpty());
        QCOMPARE(changed.size(), 0);
        c.mergePersons(b, a);
        QVERIFY(!faces.person(b).has_value());
        QCOMPARE(changed.size(), 1);
        QVERIFY(c.renamePerson(a, "Oma Erna"));
        QCOMPARE(faces.person(a)->name, QString("Oma Erna"));
        QCOMPARE(changed.size(), 2);
        QVERIFY(!c.renamePerson(a, "   "));
    }
    void personsModelShowsUnknownNumbering()
    {
        const qint64 m1 = addJpeg("a.jpg"), m2 = addJpeg("b.jpg");
        personOn(m1, "Anna");
        const qint64 u1 = personOn(m1, "", QRectF(0.6, 0.2, 0.2, 0.3));
        const qint64 u2 = personOn(m2, "");
        PersonsModel model;
        model.reload();
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.data(model.index(0), PersonsModel::NameRole).toString(), QString("Anna"));
        QCOMPARE(model.data(model.index(0), PersonsModel::NamedRole).toBool(), true);
        QCOMPARE(model.data(model.index(1), PersonsModel::NameRole).toString(), QString("Unknown #1"));
        QCOMPARE(model.data(model.index(2), PersonsModel::NameRole).toString(), QString("Unknown #2"));
        QCOMPARE(model.data(model.index(1), PersonsModel::PersonIdRole).toLongLong(), u1);
        QCOMPARE(model.data(model.index(2), PersonsModel::PersonIdRole).toLongLong(), u2);
        QCOMPARE(model.data(model.index(1), PersonsModel::CoverMediaRole).toLongLong(), m1);
        QCOMPARE(model.data(model.index(1), PersonsModel::CoverXRole).toDouble(), 0.6);
        QCOMPARE(model.data(model.index(0), PersonsModel::ImageCountRole).toInt(), 1);
    }
    void logModelListsNewestFirst()
    {
        AnalysisLog log;
        log.add("first", 3);
        log.add("second", 0);
        LogModel model;
        model.reload();
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(0), LogModel::MessageRole).toString(), QString("second"));
        QCOMPARE(model.data(model.index(1), LogModel::MediaIdRole).toLongLong(), qint64(3));
        QVERIFY(model.data(model.index(0), LogModel::TimeRole).toString().size() > 0);
    }
    void modelStatusListsMissingModels()
    {
        QTemporaryDir models;
        AnalysisController c(work.path());
        c.setModelDir(models.path());
        QCOMPARE(c.missingModels().size(), 5);
        QVERIFY(!c.facesAvailable());
        QVERIFY(!c.tagsAvailable());
        QFile f(models.filePath("face_detection_yunet_2023mar.onnx"));
        f.open(QIODevice::WriteOnly);
        f.close();
        c.refresh();
        QCOMPARE(c.missingModels().size(), 4);
        QVERIFY(c.modelDir() == models.path());
    }
    void startWithoutModelsReportsNothingAvailable()
    {
        QTemporaryDir models;
        AnalysisController c(work.path());
        c.setModelDir(models.path());
        c.setRunOptions(true, true, false, false, false, false);
        QSignalSpy done(&c, &AnalysisController::runFinished);
        c.start();
        QVERIFY(done.wait(5000));
        QCOMPARE(done[0][0].toString(), QString("unavailable"));
        QVERIFY(!c.running());
    }
    void secondStartWhileRunningIsIgnoredAndLockBlocksOtherProcess()
    {
        QTemporaryDir models;
        AnalysisController c(work.path());
        c.setModelDir(models.path());
        auto lock = AnalysisLock::tryAcquire(work.path()); // "another process" holds the analysis
        QVERIFY(lock);
        QSignalSpy done(&c, &AnalysisController::runFinished);
        c.start();
        QVERIFY(done.wait(5000));
        QCOMPARE(done[0][0].toString(), QString("busy"));
    }
    void serviceToggleUsesInstallAndEnable()
    {
        QTemporaryDir units;
        QList<QStringList> calls;
        AnalysisController c(work.path());
        c.setUnitDir(units.path());
        c.setExePath("/usr/bin/galgal-linux");
        c.setServiceRunner([&](const QStringList &args) {
            calls << args;
            return ServiceUnits::RunResult{0, args.contains("is-enabled") ? "enabled\n" : QString()};
        });
        QVERIFY(c.setServiceEnabled(true, 30));
        QVERIFY(QFile::exists(units.filePath("galgal-linux-analyze.timer")));
        QVERIFY(c.serviceInstalled());
        QVERIFY(c.serviceEnabled());
        bool enabled = false;
        for (const auto &a : calls) {
            enabled = enabled || a.contains("enable");
        }
        QVERIFY(enabled);
        QVERIFY(c.setServiceEnabled(false, 30));
        QVERIFY(!QFile::exists(units.filePath("galgal-linux-analyze.timer")));
        QVERIFY(!c.serviceInstalled());
    }
};

QTEST_GUILESS_MAIN(tst_AnalysisController)
#include "tst_analysiscontroller.moc"
