#include <QDir>
#include <QFile>
#include <QImage>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <atomic>
#include <exiv2/exiv2.hpp>
#include <stdexcept>

#include "AnalysisLog.h"
#include "AnalysisPipeline.h"
#include "AnalysisState.h"
#include "Database.h"
#include "FaceRepository.h"
#include "MediaRepository.h"
#include "OnlineFolderRepository.h"
#include "TagRepository.h"

namespace {

struct FakeDetector : FaceDetector {
    int calls = 0;
    QSet<int> throwOnCall;
    QList<DetectedFace> detect(const QImage &) override
    {
        ++calls;
        if (throwOnCall.contains(calls)) {
            throw std::runtime_error("detector exploded");
        }
        return {{QRectF(0.25, 0.25, 0.5, 0.5), 0.95}};
    }
};
struct FakeEmbedder : FaceEmbedder {
    int calls = 0;
    QString version() const override { return "fake-1"; }
    std::optional<QVector<float>> embed(const QImage &) override
    {
        ++calls;
        QVector<float> v(8, 0.f);
        v[0] = 1.f;
        return v;
    }
};
struct FakeClassifier : ImageClassifier {
    int calls = 0;
    QList<QPair<QString, double>> classify(const QImage &, int maxResults) override
    {
        ++calls;
        QList<QPair<QString, double>> all{{"dog", 0.9}, {"grass", 0.6}, {"ball", 0.3}, {"noise", 0.05}, {"x1", 0.04}, {"x2", 0.03}, {"x3", 0.02}};
        return all.mid(0, maxResults);
    }
};
struct FakeOcr : OcrEngine {
    int calls = 0;
    QString recognize(const QImage &) override
    {
        ++calls;
        return "Hallo Welt";
    }
};

}

class tst_Pipeline : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    FakeDetector detector;
    FakeEmbedder embedder;
    FakeClassifier classifier;
    FakeOcr ocr;

    AnalysisOptions allOn() const
    {
        AnalysisOptions o;
        o.faces = o.tags = o.ocr = true;
        o.classifierModel = "fake-net";
        return o;
    }
    AnalysisSteps steps() { return {&detector, &embedder, &classifier, &ocr}; }
    QString makeImage(const QString &name, int w = 64, int h = 48)
    {
        const QString p = work.filePath(name);
        QImage img(w, h, QImage::Format_RGB32);
        img.fill(Qt::blue);
        img.save(p, "PNG");
        return p;
    }
    qint64 addRow(const QString &path, qint64 mtime = 1000)
    {
        MediaRecord r;
        r.path = path;
        r.folder = QFileInfo(path).path();
        r.name = QFileInfo(path).fileName();
        r.size = QFileInfo(path).size();
        r.mtimeMs = mtime;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    AnalysisPipeline::Stats run(AnalysisPipeline &p) { return p.runOnce(nullptr); }
    static int count(const QString &sql)
    {
        QSqlQuery q(Database::connection());
        q.exec(sql);
        return q.next() ? q.value(0).toInt() : -1;
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(Database::open(work.filePath(QString("p%1.db").arg(++counter))));
        detector = {};
        embedder = {};
        classifier = {};
        ocr = {};
    }
    void eachStepRunsOnceAndStateIsStored()
    {
        const qint64 id = addRow(makeImage("a.png"));
        AnalysisPipeline p(steps(), allOn(), {}, nullptr);
        const auto s = run(p);
        QCOMPARE(s.processed, 1);
        QCOMPARE(s.failed, 0);
        QCOMPARE(detector.calls, 1);
        QCOMPARE(embedder.calls, 1);
        QCOMPARE(classifier.calls, 1);
        QCOMPARE(ocr.calls, 1);
        QCOMPARE(FaceRepository().facesOf(id).size(), 1);
        QVERIFY(FaceRepository().facesOf(id)[0].personId > 0);
        QCOMPARE(FaceRepository().facesOf(id)[0].version, QString("fake-1"));
        QCOMPARE(AnalysisState().ocrText(id), QString("Hallo Welt"));
        AnalysisState st;
        for (const auto step : {AnalysisState::Faces, AnalysisState::Classify, AnalysisState::Ocr}) {
            QVERIFY(!st.isDue(id, analysisStamp(*MediaRepository().get(id)), step));
        }
    }
    void secondRunSkipsUnchangedAndRerunsChangedFiles()
    {
        const QString path = makeImage("a.png");
        const qint64 id = addRow(path);
        AnalysisPipeline p(steps(), allOn(), {}, nullptr);
        run(p);
        QCOMPARE(run(p).processed, 0);
        QCOMPARE(detector.calls, 1);
        addRow(path, 2000); // the file changed
        QCOMPARE(run(p).processed, 1);
        QCOMPARE(detector.calls, 2);
        QCOMPARE(FaceRepository().facesOf(id).size(), 1); // old faces replaced, not doubled
        QCOMPARE(FaceRepository().persons().size(), 1);
    }
    void oneBadImageDoesNotStopTheRun()
    {
        const qint64 a = addRow(makeImage("a.png"));
        const qint64 b = addRow(makeImage("b.png"));
        const qint64 c = addRow(makeImage("c.png"));
        AnalysisOptions o = allOn();
        detector.throwOnCall = {2};
        AnalysisPipeline p(steps(), o, {}, nullptr);
        const auto s = run(p);
        QCOMPARE(s.failed, 1);
        QCOMPARE(s.processed, 2);
        QCOMPARE(classifier.calls, 3); // the other steps still ran for the bad image
        const auto log = AnalysisLog().entries(10);
        QCOMPARE(log.size(), 1);
        QVERIFY(log[0].mediaId == a || log[0].mediaId == b || log[0].mediaId == c);
        QVERIFY(log[0].message.contains("detector exploded"));
        QCOMPARE(count("SELECT COUNT(*) FROM analysis_state"), 3);
    }
    void brokenAndHugeFilesAreLogged()
    {
        const QString empty = work.filePath("empty.jpg");
        QFile(empty).open(QIODevice::WriteOnly);
        const QString junk = work.filePath("junk.jpg");
        QFile j(junk);
        QVERIFY(j.open(QIODevice::WriteOnly));
        j.write(QByteArray(1000, 'x'));
        j.close();
        // a PNG header that claims 20000 × 20000 pixels followed by nothing
        const QString huge = work.filePath("huge.png");
        QFile h(huge);
        QVERIFY(h.open(QIODevice::WriteOnly));
        h.write(QByteArray::fromHex("89504e470d0a1a0a0000000d49484452"));
        h.write(QByteArray::fromHex("00004e2000004e2008060000"));
        h.write(QByteArray(8, '\0'));
        h.close();
        const qint64 e = addRow(empty), jk = addRow(junk), hg = addRow(huge);
        const qint64 good = addRow(makeImage("good.png"));
        AnalysisPipeline p(steps(), allOn(), {}, nullptr);
        const auto s = run(p);
        QCOMPARE(s.failed, 3);
        QCOMPARE(s.processed, 1);
        QSet<qint64> logged;
        for (const auto &l : AnalysisLog().entries(10)) {
            logged.insert(l.mediaId);
        }
        QCOMPARE(logged, (QSet<qint64>{e, jk, hg}));
        QVERIFY(!logged.contains(good));
    }
    void stepsAreSkippedWhenOffOrMissing()
    {
        addRow(makeImage("a.png"));
        AnalysisOptions o = allOn();
        o.faces = false;
        o.ocr = false;
        AnalysisSteps st{&detector, &embedder, nullptr /* no classifier model */, &ocr};
        AnalysisPipeline p(st, o, {}, nullptr);
        const auto s = run(p);
        QCOMPARE(s.processed, 0); // nothing enabled and available: nothing to do
        QCOMPARE(detector.calls + embedder.calls + classifier.calls + ocr.calls, 0);
        QCOMPARE(count("SELECT COUNT(*) FROM analysis_state"), 0); // and nothing is marked, so enabling later still works
    }
    void autoTagsRespectMaxAndMinConfidenceAndKeepManual()
    {
        const qint64 id = addRow(makeImage("a.png"));
        TagRepository().addManual({id}, "Dog");
        AnalysisOptions o = allOn();
        o.faces = o.ocr = false;
        o.maxTags = 3;
        o.minTagConfidence = 0.5;
        AnalysisPipeline p(steps(), o, {}, nullptr);
        run(p);
        QStringList names;
        for (const auto &t : TagRepository().tagsOf(id)) {
            names << t.name + (t.source == TagSource::Auto ? "/auto" : "/manual");
        }
        names.sort();
        // "dog" collides with the manual "Dog" (manual wins), "grass" passes, "ball" is below 0.5
        QCOMPARE(names, (QStringList{"Dog/manual", "grass/auto"}));
    }
    void cloudRowsOnlyInMlFolders()
    {
        const QString local = makeImage("cloud.png");
        MediaRecord in, out;
        in.path = "nextcloud:/Fotos/a.jpg";
        in.folder = "nextcloud:/Fotos";
        in.name = "a.jpg";
        in.mtimeMs = 1;
        in.type = MediaType::Photo;
        in.source = 1;
        out = in;
        out.path = "nextcloud:/Privat/b.jpg";
        out.folder = "nextcloud:/Privat";
        out.name = "b.jpg";
        const qint64 inId = MediaRepository().upsert(in), outId = MediaRepository().upsert(out);
        MediaRepository().updateCloud(inId, 1, "/Fotos/a.jpg", "e1", 0);
        MediaRepository().updateCloud(outId, 1, "/Privat/b.jpg", "e2", 0);
        OnlineFolderRepository folders;
        folders.setSelected({"/Fotos", "/Privat"});
        folders.setMlEnabled("/Fotos", true);
        QStringList asked;
        AnalysisPipeline p(steps(), allOn(), {}, [&](const MediaRecord &r) -> std::optional<QString> {
            asked << r.path;
            return local;
        });
        run(p);
        QCOMPARE(asked, QStringList{"nextcloud:/Fotos/a.jpg"});
    }
    void conditionsPauseTheRun()
    {
        addRow(makeImage("a.png"));
        addRow(makeImage("b.png"));
        AnalysisConditions c;
        c.onlyOnAc = true;
        c.onAcPower = [] { return false; };
        AnalysisPipeline p(steps(), allOn(), c, nullptr);
        const auto s = run(p);
        QCOMPARE(s.processed, 0);
        QCOMPARE(s.skipped, 2);
        QCOMPARE(s.failed, 0);
        QCOMPARE(detector.calls, 0);
        QCOMPARE(count("SELECT COUNT(*) FROM analysis_log"), 0);
        c.onAcPower = [] { return true; };
        c.onlyUnmetered = true;
        c.unmetered = [] { return false; };
        AnalysisPipeline p2(steps(), allOn(), c, nullptr);
        QCOMPARE(run(p2).skipped, 2);
        c.unmetered = [] { return true; };
        AnalysisPipeline p3(steps(), allOn(), c, nullptr);
        QCOMPARE(run(p3).processed, 2);
    }
    void cancelStopsBetweenImages()
    {
        for (int i = 0; i < 5; ++i) {
            addRow(makeImage(QString("i%1.png").arg(i)));
        }
        std::atomic_bool cancel{false};
        AnalysisPipeline p(steps(), allOn(), {}, nullptr);
        bool armed = true;
        connect(&p, &AnalysisPipeline::progress, this, [&](int done, int) {
            if (armed && done == 2) {
                cancel = true;
            }
        });
        const auto s = p.runOnce(&cancel);
        QCOMPARE(s.processed, 2);
        QCOMPARE(s.failed, 0);
        QCOMPARE(detector.calls, 2);
        cancel = false;
        armed = false;
        QCOMPARE(p.runOnce(&cancel).processed, 3); // the rest is picked up later
    }
    void vanishedFileIsLoggedNotRetriedForever()
    {
        const QString path = makeImage("gone.png");
        const qint64 id = addRow(path);
        QFile::remove(path);
        AnalysisPipeline p(steps(), allOn(), {}, nullptr);
        QCOMPARE(run(p).failed, 1);
        QCOMPARE(run(p).failed, 0); // not tried again …
        QCOMPARE(count("SELECT COUNT(*) FROM analysis_log"), 1);
        makeImage("gone.png");
        addRow(path, 5000); // … until the file changes
        QCOMPARE(run(p).processed, 1);
        QCOMPARE(AnalysisLog().entries(10).size(), 1);
        Q_UNUSED(id);
    }
    void metadataWritesDoNotMakeTheAnalysisRunAgain()
    {
        const QString path = makeImage("m.png");
        const qint64 id = addRow(path);
        AnalysisPipeline p(steps(), allOn(), {}, nullptr);
        run(p);
        QCOMPARE(detector.calls, 1);
        // our own XMP/GPS writes change the size but not the picture
        MediaRecord r = *MediaRepository().get(id);
        r.size += 4096;
        MediaRepository().upsert(r);
        QCOMPARE(run(p).processed, 0);
        QCOMPARE(detector.calls, 1);
        // a different picture (crop) is analysed again, even if the modification time was restored
        r.width += 10;
        MediaRepository().upsert(r);
        QCOMPARE(run(p).processed, 1);
        QCOMPARE(detector.calls, 2);
    }
    void cloudGpsIsReadFromTheHeader()
    {
        const QString local = work.filePath("gps.jpg");
        QImage img(64, 48, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(local, "JPEG"));
        auto exif = Exiv2::ImageFactory::open(local.toStdString());
        exif->readMetadata();
        Exiv2::ExifData &d = exif->exifData();
        d["Exif.GPSInfo.GPSLatitudeRef"] = "N";
        d["Exif.GPSInfo.GPSLatitude"] = "48/1 30/1 0/1";
        d["Exif.GPSInfo.GPSLongitudeRef"] = "E";
        d["Exif.GPSInfo.GPSLongitude"] = "9/1 15/1 0/1";
        exif->setExifData(d);
        exif->writeMetadata();

        MediaRecord r;
        r.path = "nextcloud:/Fotos/c.jpg";
        r.folder = "nextcloud:/Fotos";
        r.name = "c.jpg";
        r.mtimeMs = 1;
        r.type = MediaType::Photo;
        r.source = 1;
        const qint64 id = MediaRepository().upsert(r);
        MediaRepository().updateCloud(id, 1, "/Fotos/c.jpg", "e", 0);
        OnlineFolderRepository folders;
        folders.setSelected({"/Fotos"});
        folders.setMlEnabled("/Fotos", true);
        AnalysisOptions o;
        o.cloudGps = true;
        int downloads = 0;
        AnalysisPipeline p(steps(), o, {}, [&](const MediaRecord &) -> std::optional<QString> {
            ++downloads;
            return local;
        });
        QCOMPARE(run(p).processed, 1);
        const auto row = *MediaRepository().get(id);
        QVERIFY(row.lat && row.lon);
        QVERIFY(qAbs(*row.lat - 48.5) < 1e-6);
        QVERIFY(qAbs(*row.lon - 9.25) < 1e-6);
        QCOMPARE(run(p).processed, 0); // has GPS now: no second download
        QCOMPARE(downloads, 1);
        // a cloud picture without GPS is looked at once, not at every run
        MediaRepository().updateGps(id, std::nullopt, std::nullopt);
        const QString plain = makeImage("plain.png");
        AnalysisPipeline p2(steps(), o, {}, [&](const MediaRecord &) -> std::optional<QString> { ++downloads; return plain; });
        QCOMPARE(run(p2).processed, 0); // already marked for this version of the file
        QCOMPARE(downloads, 1);
    }
};

QTEST_GUILESS_MAIN(tst_Pipeline)
#include "tst_pipeline.moc"
