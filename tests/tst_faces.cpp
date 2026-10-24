#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "AnalysisLog.h"
#include "AnalysisState.h"
#include "Database.h"
#include "FaceRepository.h"
#include "MediaRepository.h"

class tst_Faces : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    FaceRepository faces;

    static qint64 addMedia(const QString &path, qint64 mtime = 1000)
    {
        MediaRecord r;
        r.path = path;
        r.folder = QFileInfo(path).path();
        r.name = QFileInfo(path).fileName();
        r.mtimeMs = mtime;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static FaceRecord face(double w = 0.2, double confidence = 0.9)
    {
        FaceRecord f;
        f.box = QRectF(0.1, 0.1, w, w);
        f.confidence = confidence;
        f.embedding = QByteArray(8, 'x');
        f.version = "sface-1";
        return f;
    }
    // a person with the given faces on the given media
    qint64 personWith(const QList<qint64> &mediaIds, const QString &name = {})
    {
        const qint64 person = faces.createPerson("sface-1");
        for (const qint64 m : mediaIds) {
            const auto ids = faces.addFaces(m, {face()});
            faces.assignFace(ids[0], person);
        }
        if (!name.isEmpty()) {
            faces.rename(person, name);
        }
        return person;
    }
    static int scalar(const QString &sql)
    {
        QSqlQuery q(Database::connection());
        q.exec(sql);
        return q.next() ? q.value(0).toInt() : -1;
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("f%1.db").arg(++counter)))); }

    void facesCascadeWithMedia()
    {
        const qint64 m = addMedia("/x/a.jpg");
        const qint64 p = personWith({m});
        QCOMPARE(faces.facesOf(m).size(), 1);
        MediaRepository().removeByPaths({"/x/a.jpg"});
        QCOMPARE(scalar("SELECT COUNT(*) FROM faces"), 0);
        QCOMPARE(faces.removeOrphanPersons(), 1); // the person lost its only face
        QVERIFY(!faces.person(p).has_value());
    }
    void facesRoundTrip()
    {
        const qint64 m = addMedia("/x/a.jpg");
        FaceRecord f = face(0.3, 0.77);
        f.box = QRectF(0.25, 0.5, 0.3, 0.2);
        const auto ids = faces.addFaces(m, {f, face()});
        QCOMPARE(ids.size(), 2);
        const auto back = faces.facesOf(m);
        QCOMPARE(back.size(), 2);
        QCOMPARE(back[0].box, QRectF(0.25, 0.5, 0.3, 0.2));
        QVERIFY(qAbs(back[0].confidence - 0.77) < 1e-9);
        QCOMPARE(back[0].embedding, QByteArray(8, 'x'));
        QCOMPARE(back[0].version, QString("sface-1"));
        QCOMPARE(back[0].personId, qint64(0));
        faces.clearFacesOf(m);
        QVERIFY(faces.facesOf(m).isEmpty());
    }
    void renameToExistingNameAsksForMerge()
    {
        const qint64 a = personWith({addMedia("/x/1.jpg")});
        const qint64 b = personWith({addMedia("/x/2.jpg")});
        QCOMPARE(faces.rename(a, "  Oma  ").kind, FaceRepository::RenameResult::Renamed);
        QCOMPARE(faces.person(a)->name, QString("Oma")); // trimmed
        const auto clash = faces.rename(b, "oma");        // case does not matter
        QCOMPARE(clash.kind, FaceRepository::RenameResult::WouldMerge);
        QCOMPARE(clash.otherId, a);
        QVERIFY(faces.person(b)->name.isEmpty());         // nothing renamed yet
        QCOMPARE(faces.rename(a, "OMA").kind, FaceRepository::RenameResult::Renamed); // same person, other spelling
        QCOMPARE(faces.person(a)->name, QString("OMA"));
        QCOMPARE(faces.rename(b, "   ").kind, FaceRepository::RenameResult::Invalid);
        QCOMPARE(faces.rename(b, "").kind, FaceRepository::RenameResult::Invalid);
        for (const QString &odd : {QString("A;B"), QString("🏖️ Strand"), QString("Ärger über Öl"), QString(300, 'x')}) {
            QCOMPARE(faces.rename(b, odd).kind, FaceRepository::RenameResult::Renamed);
            QCOMPARE(faces.person(b)->name, odd);
        }
    }
    void mergeMovesAllFaces()
    {
        const qint64 m1 = addMedia("/x/1.jpg");
        const qint64 m2 = addMedia("/x/2.jpg");
        const qint64 m3 = addMedia("/x/3.jpg");
        const qint64 a = personWith({m1, m2}, "Oma");
        const qint64 b = personWith({m2, m3});
        faces.merge(b, a);
        QVERIFY(!faces.person(b).has_value());
        const auto info = *faces.person(a);
        QCOMPARE(info.faceCount, 4);
        QCOMPARE(info.imageCount, 3); // m2 has two faces of the merged person but counts once
        QCOMPARE(faces.mediaOfPerson(a).size(), 3);
        QCOMPARE(info.name, QString("Oma")); // the target keeps its name
        // merging into itself or into nothing changes nothing
        faces.merge(a, a);
        faces.merge(a, 999999);
        QCOMPARE(faces.person(a)->faceCount, 4);
    }
    void orphanPersonsAreRemoved()
    {
        const qint64 used = personWith({addMedia("/x/1.jpg")});
        const qint64 empty = faces.createPerson("sface-1");
        QCOMPARE(faces.removeOrphanPersons(), 1);
        QVERIFY(faces.person(used).has_value());
        QVERIFY(!faces.person(empty).has_value());
        QCOMPARE(faces.removeOrphanPersons(), 0);
    }
    void personRepresentativeIsStable()
    {
        const qint64 m = addMedia("/x/1.jpg");
        const qint64 person = faces.createPerson("sface-1");
        const auto ids = faces.addFaces(m, {face(0.1, 0.9), face(0.3, 0.9), face(0.3, 0.9)});
        for (const qint64 id : ids) {
            faces.assignFace(id, person);
        }
        // biggest and most confident wins, ties go to the lowest id
        QCOMPARE(faces.person(person)->coverFaceId, ids[1]);
        QCOMPARE(faces.person(person)->coverMediaId, m);
        QCOMPARE(faces.person(person)->coverFaceId, ids[1]); // asking again gives the same
    }
    void personsListAndNames()
    {
        const qint64 m1 = addMedia("/x/1.jpg");
        const qint64 m2 = addMedia("/x/2.jpg");
        const qint64 anna = personWith({m1}, "Anna");
        const qint64 unknown = personWith({m1, m2});
        const qint64 oma = personWith({m2}, "oma");
        const auto list = faces.persons();
        QCOMPARE(list.size(), 3);
        QCOMPARE(list[0].name, QString("Anna"));   // named first, ignoring case …
        QCOMPARE(list[1].name, QString("oma"));
        QCOMPARE(list[2].id, unknown);              // … unnamed ones last
        QCOMPARE(list[2].imageCount, 2);
        QCOMPARE(faces.personNamesOf(m1), QStringList{"Anna"});
        QCOMPARE(faces.personNamesOf(m2), QStringList{"oma"});
        Q_UNUSED(anna);
        Q_UNUSED(oma);
    }
    void logPrunesAndOrders()
    {
        AnalysisLog log;
        for (int i = 0; i < 30; ++i) {
            log.add(QString("entry %1").arg(i), i % 3);
        }
        auto entries = log.entries(10);
        QCOMPARE(entries.size(), 10);
        QCOMPARE(entries[0].message, QString("entry 29")); // newest first
        QCOMPARE(entries[0].mediaId, qint64(29 % 3));
        log.prune(12);
        QCOMPARE(log.entries(100).size(), 12);
        QCOMPARE(log.entries(100).last().message, QString("entry 18"));
        log.add("", 5);
        QVERIFY(log.entries(100).size() >= 1); // empty messages are accepted and harmless
    }
    void analysisStateResetsWhenFileChanges()
    {
        const qint64 m = addMedia("/x/1.jpg", 1000);
        AnalysisState state;
        QVERIFY(state.isDue(m, 1000, AnalysisState::Faces));
        state.markDone(m, 1000, AnalysisState::Faces, 5000);
        QVERIFY(!state.isDue(m, 1000, AnalysisState::Faces));
        QVERIFY(state.isDue(m, 1000, AnalysisState::Ocr)); // other steps are independent
        state.markDone(m, 1000, AnalysisState::Ocr, 5001);
        QVERIFY(!state.isDue(m, 1000, AnalysisState::Ocr));
        // the file changed (new mtime): everything is due again
        QVERIFY(state.isDue(m, 2000, AnalysisState::Faces));
        QVERIFY(state.isDue(m, 2000, AnalysisState::Ocr));
        state.markDone(m, 2000, AnalysisState::Faces, 6000);
        QVERIFY(!state.isDue(m, 2000, AnalysisState::Faces));
        QVERIFY(state.isDue(m, 2000, AnalysisState::Ocr)); // marking one step with the new mtime does not revive an old OCR mark
        state.reset(m);
        QVERIFY(state.isDue(m, 2000, AnalysisState::Faces));
        // gone with the media
        state.markDone(m, 2000, AnalysisState::Faces, 7000);
        MediaRepository().removeByPaths({"/x/1.jpg"});
        QCOMPARE(scalar("SELECT COUNT(*) FROM analysis_state"), 0);
    }
    void filterByPerson()
    {
        const qint64 m1 = addMedia("/x/1.jpg");
        const qint64 m2 = addMedia("/x/2.jpg");
        addMedia("/x/3.jpg");
        const qint64 anna = personWith({m1, m2}, "Anna");
        personWith({m2});
        MediaFilter f;
        f.personId = anna;
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 2);
        f.personId = 999999;
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 0);
        f.personId = 0;
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 3); // no person = no restriction
    }
    void ocrTextTableExists()
    {
        const qint64 m = addMedia("/x/1.jpg");
        QSqlQuery q(Database::connection());
        q.prepare("INSERT INTO media_ocr(media_id, text) VALUES (?, ?)");
        q.addBindValue(m);
        q.addBindValue("Hallo Welt");
        QVERIFY(q.exec());
        MediaRepository().removeByPaths({"/x/1.jpg"});
        QCOMPARE(scalar("SELECT COUNT(*) FROM media_ocr"), 0);
    }
};

QTEST_GUILESS_MAIN(tst_Faces)
#include "tst_faces.moc"
