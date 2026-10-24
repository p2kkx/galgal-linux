#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <random>

#include "AnalysisSteps.h"
#include "Database.h"
#include "FaceClustering.h"
#include "FaceRepository.h"
#include "MediaRepository.h"

namespace {
constexpr int kDim = 128;

QVector<float> axis(int i, double noise = 0, unsigned seed = 1)
{
    QVector<float> v(kDim, 0.f);
    v[i] = 1.f;
    if (noise > 0) {
        std::mt19937 g(seed);
        std::normal_distribution<double> n(0, noise);
        for (float &f : v) {
            f += float(n(g));
        }
    }
    FaceMath::l2Normalize(v);
    return v;
}
}

class tst_Clustering : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    qint64 media = 0;
    FaceRepository repo;

    qint64 newFace(const QVector<float> &emb, const QString &version = "sface-1")
    {
        FaceRecord f;
        f.box = QRectF(0.1, 0.1, 0.2, 0.2);
        f.confidence = 0.9;
        f.embedding = FaceMath::toBytes(emb);
        f.version = version;
        return repo.addFaces(media, {f})[0];
    }
    qint64 personOf(qint64 faceId) const
    {
        for (const auto &f : repo.facesOf(media)) {
            if (f.id == faceId) {
                return f.personId;
            }
        }
        return 0;
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(Database::open(work.filePath(QString("c%1.db").arg(++counter))));
        MediaRecord r;
        r.path = "/x/a.jpg";
        r.folder = "/x";
        r.name = "a.jpg";
        r.type = MediaType::Photo;
        media = MediaRepository().upsert(r);
    }
    void similarFacesJoinOnePerson()
    {
        FaceClustering c(repo);
        const qint64 a = newFace(axis(0, 0.02, 1)), b = newFace(axis(0, 0.02, 2));
        const qint64 pa = c.assign(a, axis(0, 0.02, 1), "sface-1");
        repo.assignFace(a, pa);
        const qint64 pb = c.assign(b, axis(0, 0.02, 2), "sface-1");
        QVERIFY(pa > 0);
        QCOMPARE(pb, pa);
        QCOMPARE(repo.persons().size(), 1);
        QCOMPARE(personOf(b), pa); // assign() stores the assignment itself
    }
    void dissimilarFacesMakeNewPeople()
    {
        FaceClustering c(repo);
        const qint64 p0 = c.assign(newFace(axis(0)), axis(0), "sface-1");
        const qint64 p1 = c.assign(newFace(axis(1)), axis(1), "sface-1");
        QVERIFY(p0 != p1);
        QCOMPARE(repo.persons().size(), 2);
    }
    void thresholdBoundary()
    {
        FaceClustering c(repo);
        const qint64 p0 = c.assign(newFace(axis(0)), axis(0), "sface-1");
        auto atCos = [](double cosv) {
            QVector<float> v(kDim, 0.f);
            v[0] = float(cosv);
            v[1] = float(std::sqrt(1 - cosv * cosv));
            return v;
        };
        QCOMPARE(c.assign(newFace(atCos(0.363)), atCos(0.363), "sface-1"), p0);    // exactly the threshold belongs
        // fresh database: the first answer moved the representative, so the second probe needs its own start
        init();
        FaceClustering c2(repo);
        const qint64 q0 = c2.assign(newFace(axis(0)), axis(0), "sface-1");
        QVERIFY(c2.assign(newFace(atCos(0.36)), atCos(0.36), "sface-1") != q0);    // just below does not
    }
    void representativeIsTheNormalisedMean()
    {
        FaceClustering c(repo);
        QVector<float> a = axis(0), b = axis(1);
        QVector<float> a2(kDim, 0.f), b2(kDim, 0.f);
        // two members at ±30° around axis 0 so both are within the threshold of each other and of the mean
        a2[0] = std::cos(0.5f); a2[1] = std::sin(0.5f);
        b2[0] = std::cos(0.5f); b2[1] = -std::sin(0.5f);
        const qint64 p = c.assign(newFace(a2), a2, "sface-1");
        QCOMPARE(c.assign(newFace(b2), b2, "sface-1"), p);
        const auto rep = FaceMath::fromBytes(repo.person(p)->embedding);
        QCOMPARE(rep.size(), kDim);
        QVERIFY(qAbs(rep[0] - 1.f) < 1e-5);
        QVERIFY(qAbs(rep[1]) < 1e-5);
        double len = 0;
        for (const float f : rep) {
            len += f * f;
        }
        QVERIFY(qAbs(len - 1.0) < 1e-5);
        Q_UNUSED(a);
        Q_UNUSED(b);
    }
    void versionsNeverMix()
    {
        FaceClustering c(repo);
        const qint64 p1 = c.assign(newFace(axis(0), "v1"), axis(0), "v1");
        const qint64 p2 = c.assign(newFace(axis(0), "v2"), axis(0), "v2"); // identical vector, other model
        QVERIFY(p1 != p2);
        QCOMPARE(repo.person(p1)->embeddingVersion, QString("v1"));
        QCOMPARE(repo.person(p2)->embeddingVersion, QString("v2"));
        c.recluster();
        QCOMPARE(repo.persons().size(), 2);
    }
    void namedPersonKeepsNameAfterRecluster()
    {
        FaceClustering c(repo);
        QList<qint64> faces;
        for (int i = 0; i < 3; ++i) {
            faces << newFace(axis(0, 0.02, 10 + i));
            c.assign(faces.last(), axis(0, 0.02, 10 + i), "sface-1");
        }
        faces << newFace(axis(5));
        c.assign(faces.last(), axis(5), "sface-1");
        const qint64 oma = personOf(faces[0]);
        QCOMPARE(repo.rename(oma, "Oma").kind, FaceRepository::RenameResult::Renamed);
        // scramble the assignment: one person for everything
        const qint64 junk = repo.createPerson("sface-1");
        for (const qint64 f : faces) {
            repo.assignFace(f, junk);
        }
        c.recluster();
        QCOMPARE(repo.persons().size(), 2);
        QCOMPARE(personOf(faces[0]), personOf(faces[1]));
        QVERIFY(personOf(faces[0]) != personOf(faces[3]));
        QCOMPARE(repo.person(personOf(faces[0]))->name, QString("")); // the junk person was unnamed: overlap decides, no name appears from nowhere
        // the name follows the faces: name the big cluster, move one of its faces and the lone face into another person
        repo.rename(personOf(faces[0]), "Oma");
        const qint64 other = repo.createPerson("sface-1");
        repo.assignFace(faces[1], other);
        repo.assignFace(faces[3], other);
        c.recluster();
        QCOMPARE(repo.person(personOf(faces[0]))->name, QString("Oma")); // 2 of 3 faces stayed with Oma
        QCOMPARE(personOf(faces[0]), personOf(faces[1]));
        QCOMPARE(repo.persons().size(), 2);
    }
    void emptyAndZeroVectorsAreIgnored()
    {
        FaceClustering c(repo);
        QCOMPARE(c.assign(newFace({}), {}, "sface-1"), qint64(0));
        QCOMPARE(c.assign(newFace(QVector<float>(kDim, 0.f)), QVector<float>(kDim, 0.f), "sface-1"), qint64(0));
        QCOMPARE(repo.persons().size(), 0);
        c.recluster(); // must not crash or create people either
        QCOMPARE(repo.persons().size(), 0);
    }
    void orderDoesNotChangeTheClusterCountForWellSeparatedData()
    {
        QList<QVector<float>> data;
        for (int person = 0; person < 4; ++person) {
            for (int k = 0; k < 5; ++k) {
                data << axis(person * 10, 0.02, unsigned(person * 100 + k));
            }
        }
        QList<int> counts;
        for (int run = 0; run < 3; ++run) {
            QVERIFY(Database::open(work.filePath(QString("o%1_%2.db").arg(counter).arg(run))));
            MediaRecord r;
            r.path = "/x/a.jpg"; r.folder = "/x"; r.name = "a.jpg"; r.type = MediaType::Photo;
            media = MediaRepository().upsert(r);
            auto order = data;
            std::mt19937 g(run + 7);
            std::shuffle(order.begin(), order.end(), g);
            FaceClustering c(repo);
            for (const auto &v : order) {
                c.assign(newFace(v), v, "sface-1");
            }
            counts << repo.persons().size();
        }
        QCOMPARE(counts, (QList<int>{4, 4, 4}));
    }
};

QTEST_GUILESS_MAIN(tst_Clustering)
#include "tst_clustering.moc"
