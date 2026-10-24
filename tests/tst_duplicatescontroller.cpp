#include <QImage>
#include <QMetaMethod>
#include <QPainter>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <random>

#include "Database.h"
#include "DuplicatesController.h"
#include "MediaRepository.h"

class tst_DuplicatesController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    QString makePng(const QString &name, unsigned seed, int w = 180, int h = 120)
    {
        std::mt19937 g(seed);
        QImage img(w, h, QImage::Format_RGB32);
        QPainter p(&img);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 9; ++x) {
                const int v = int(g() % 256);
                p.fillRect(x * w / 9, y * h / 8, w / 9 + 1, h / 8 + 1, QColor(v, (v * 3) % 256, 255 - v));
            }
        }
        p.end();
        const QString path = work.filePath(name);
        img.save(path, "PNG");
        MediaRecord r;
        r.path = path;
        r.folder = work.path();
        r.name = name;
        r.size = QFileInfo(path).size();
        r.mtimeMs = 1000;
        r.width = w;
        r.height = h;
        r.type = MediaType::Photo;
        MediaRepository().upsert(r);
        return path;
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("c%1.db").arg(++counter)))); }

    void scanReportsProgressAndGroupsMostCopiesFirst()
    {
        makePng("a1.png", 1);
        makePng("a2.png", 1, 360, 240);
        makePng("b1.png", 2);
        makePng("b2.png", 2);
        makePng("b3.png", 2);
        makePng("solo.png", 3);
        DuplicatesController c;
        QSignalSpy progress(&c, &DuplicatesController::progressChanged);
        QSignalSpy done(&c, &DuplicatesController::scanFinished);
        c.scan({});
        QVERIFY(c.scanning());
        QVERIFY(done.wait(15000));
        QVERIFY(!c.scanning());
        QVERIFY(progress.size() > 0);
        const QVariantList groups = c.groups();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups[0].toMap()["items"].toList().size(), 3); // most copies first
        QCOMPARE(groups[1].toMap()["items"].toList().size(), 2);
        QCOMPARE(c.groupCount(), 2);
    }
    void groupListMarksBestCopyAndShowsPaths()
    {
        makePng("small.png", 5, 180, 120);
        const QString big = makePng("big.png", 5, 360, 240);
        DuplicatesController c;
        QSignalSpy done(&c, &DuplicatesController::scanFinished);
        c.scan({});
        QVERIFY(done.wait(15000));
        const QVariantList items = c.groups()[0].toMap()["items"].toList();
        QCOMPARE(items.size(), 2);
        int best = 0;
        for (const QVariant &v : items) {
            const QVariantMap m = v.toMap();
            QVERIFY(QFileInfo::exists(m["path"].toString()));
            QVERIFY(m["width"].toInt() > 0);
            if (m["best"].toBool()) {
                ++best;
                QCOMPARE(m["path"].toString(), big);
            }
        }
        QCOMPARE(best, 1);
    }
    void cancelKeepsHashesDone()
    {
        for (int i = 0; i < 8; ++i) {
            makePng(QString("i%1.png").arg(i), 100 + i);
        }
        DuplicatesController c;
        QSignalSpy done(&c, &DuplicatesController::scanFinished);
        QObject::connect(&c, &DuplicatesController::progressChanged, &c, [&] {
            if (c.progressDone() >= 2) {
                c.cancel();
            }
        });
        c.scan({});
        QVERIFY(done.wait(15000));
        QVERIFY(done[0][0].toBool()); // cancelled
        QSqlQuery q(Database::connection());
        q.exec("SELECT COUNT(*) FROM media WHERE phash_stamp IS NOT NULL");
        q.next();
        QVERIFY(q.value(0).toInt() >= 2);
        QVERIFY(q.value(0).toInt() < 8);
    }
    void secondScanWhileRunningIsIgnored()
    {
        makePng("a.png", 1);
        DuplicatesController c;
        QSignalSpy done(&c, &DuplicatesController::scanFinished);
        c.scan({});
        c.scan({});
        QVERIFY(done.wait(15000));
        QTest::qWait(200);
        QCOMPARE(done.size(), 1);
    }
    void neverDeletesOnItsOwn()
    {
        const QMetaObject *mo = &DuplicatesController::staticMetaObject;
        for (int i = mo->methodOffset(); i < mo->methodCount(); ++i) { // own methods, not QObject::deleteLater
            const QString name = QString::fromLatin1(mo->method(i).name()).toLower();
            QVERIFY2(!name.contains("delete") && !name.contains("remove") && !name.contains("trash"), qPrintable(name));
        }
    }
};

QTEST_GUILESS_MAIN(tst_DuplicatesController)
#include "tst_duplicatescontroller.moc"
