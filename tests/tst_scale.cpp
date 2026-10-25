#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <random>

#include "Database.h"
#include "DuplicateFinder.h"
#include "LibraryScanner.h"
#include "MapClustering.h"
#include "MediaRepository.h"
#include "SearchIndex.h"
#include "TagRepository.h"

// Budgets for a library of 100 000 pictures. Heavy: only runs with GALGAL_SCALE_TESTS=1.
class tst_Scale : public QObject
{
    Q_OBJECT
    QTemporaryDir work;

    static void fill(int rows)
    {
        QSqlDatabase db = Database::connection();
        db.transaction();
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO media(path, folder, name, size, mtime_ms, ctime_ms, birth_ms, smart_ms, width, height, media_type, latitude, longitude, phash, phash_stamp)"
                    " VALUES (?, ?, ?, ?, ?, 1, 1, ?, 4000, 3000, 0, ?, ?, ?, ?)");
        std::mt19937_64 g(42);
        std::uniform_real_distribution<double> lat(-60, 70), lon(-170, 170);
        for (int i = 0; i < rows; ++i) {
            ins.addBindValue(QString("/lib/f%1/img_%2.jpg").arg(i % 400).arg(i));
            ins.addBindValue(QString("/lib/f%1").arg(i % 400));
            ins.addBindValue(QString("img_%1.jpg").arg(i));
            ins.addBindValue(qint64(1000000 + i));
            ins.addBindValue(qint64(1600000000000) + qint64(i) * 60000);
            ins.addBindValue(qint64(1600000000000) + qint64(i) * 60000);
            if (i % 3 == 0) {
                ins.addBindValue(lat(g));
                ins.addBindValue(lon(g));
            } else {
                ins.addBindValue(QVariant());
                ins.addBindValue(QVariant());
            }
            ins.addBindValue(qint64(g()));
            ins.addBindValue(qint64(1600000000000) * 31 + qint64(4000) * 7919 + qint64(3000) * 104729 + 1 + 0); // analysisStamp of mtime 1600000000000+..: not trusted, see below
            QVERIFY(ins.exec());
        }
        db.commit();
        QSqlQuery(db).exec("UPDATE media SET phash_stamp = mtime_ms * 31 + width * 7919 + height * 104729 + orientation");
    }

private Q_SLOTS:
    void initTestCase()
    {
        if (qEnvironmentVariable("GALGAL_SCALE_TESTS") != "1") {
            QSKIP("heavy: set GALGAL_SCALE_TESTS=1");
        }
        QVERIFY(Database::open(work.filePath("scale.db")));
        QElapsedTimer t;
        t.start();
        fill(100000);
        qInfo() << "filled 100000 rows in" << t.elapsed() << "ms";
        // tags on every 7th picture, search index straight from SQL (SearchIndex::reindexAll goes through the repositories)
        QSqlDatabase db = Database::connection();
        db.transaction();
        QSqlQuery fts(db);
        fts.prepare("INSERT INTO search_fts(rowid, media_id, name, tags, people, ocr) SELECT id, id, name, CASE WHEN id % 7 = 0 THEN 'holiday beach' ELSE '' END, '', CASE WHEN id % 997 = 0 THEN 'Fahrplan Bahnhof' ELSE '' END FROM media");
        QVERIFY(fts.exec());
        db.commit();
    }

    void firstPageOfTheGridLoads()
    {
        QElapsedTimer t;
        t.start();
        const auto rows = MediaRepository().list(SortMode::Smart, MediaFilter{});
        const qint64 ms = t.elapsed();
        qInfo() << "grid list of" << rows.size() << "rows:" << ms << "ms";
        QCOMPARE(rows.size(), 100000);
        QVERIFY2(ms < 1500, qPrintable(QString("%1 ms").arg(ms))); // the whole list incl. section building; the first page is drawn from it
    }
    void searchStaysFast()
    {
        SearchIndex index;
        SearchQuery q;
        q.text = "bahnhof";
        QElapsedTimer t;
        t.start();
        const auto hits = index.search(q);
        const qint64 ms = t.elapsed();
        qInfo() << "search" << hits.size() << "hits:" << ms << "ms";
        QVERIFY(hits.size() > 50);
        QVERIFY2(ms < 100, qPrintable(QString("%1 ms").arg(ms)));
        q.text = "holiday be"; // prefix on 14 000 rows
        t.restart();
        const auto many = index.search(q);
        qInfo() << "search" << many.size() << "hits (prefix):" << t.elapsed() << "ms";
        QVERIFY(many.size() > 10000);
        QVERIFY2(t.elapsed() < 600, qPrintable(QString("%1 ms").arg(t.elapsed())));
    }
    void mapClusteringStaysFast()
    {
        QElapsedTimer t;
        t.start();
        QList<GeoPoint> points;
        for (const auto &r : MediaRepository().geoRows(std::nullopt)) {
            points.append({r.lat, r.lon, r.id, r.smartMs});
        }
        const qint64 load = t.elapsed();
        t.restart();
        const auto clusters = clusterPoints(points, 4);
        qInfo() << points.size() << "points: load" << load << "ms, cluster" << t.elapsed() << "ms," << clusters.size() << "clusters";
        QVERIFY2(load + t.elapsed() < 300, qPrintable(QString("%1 ms").arg(load + t.elapsed())));
    }
    void duplicateGroupsStayFast()
    {
        DuplicateFinder f([](const MediaRecord &) -> std::optional<QImage> { return std::nullopt; });
        QElapsedTimer t;
        t.start();
        const auto groups = f.groups({});
        qInfo() << "duplicate groups:" << groups.size() << "in" << t.elapsed() << "ms";
        QVERIFY2(t.elapsed() < 3000, qPrintable(QString("%1 ms").arg(t.elapsed())));
    }
    void unchangedLibraryScanIsQuick()
    {
        const QString root = work.filePath("lib");
        const int files = 20000;
        for (int i = 0; i < files; ++i) {
            const QString dir = root + QString("/d%1").arg(i % 100);
            if (i < 100) {
                QDir().mkpath(dir);
            }
            QFile f(dir + QString("/p%1.jpg").arg(i));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        Database::open(work.filePath("scan.db"));
        LibraryScanner scanner;
        ScanOptions o;
        o.roots = {root};
        QElapsedTimer t;
        t.start();
        const auto first = scanner.scan(o);
        qInfo() << "first scan of" << files << "files:" << t.elapsed() << "ms (added" << first.added << ")";
        t.restart();
        const auto again = scanner.scan(o);
        const qint64 ms = t.elapsed();
        qInfo() << "unchanged scan of" << files << "files:" << ms << "ms";
        QCOMPARE(again.added + again.updated + again.removed, 0);
        QVERIFY2(ms < 2000, qPrintable(QString("%1 ms").arg(ms))); // ×5 for 100 000 stays under the 5 s budget
    }
};

QTEST_GUILESS_MAIN(tst_Scale)
#include "tst_scale.moc"
