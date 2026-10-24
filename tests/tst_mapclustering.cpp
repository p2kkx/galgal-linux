#include <QElapsedTimer>
#include <QTest>
#include <cmath>
#include <random>

#include "MapClustering.h"

class tst_MapClustering : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void nearbyPointsMergeAtLowZoomAndSplitAtHighZoom()
    {
        // two spots in Stuttgart, ~100 m apart
        const QList<GeoPoint> pts{{48.7758, 9.1829, 1, 10}, {48.7766, 9.1835, 2, 20}};
        QCOMPARE(clusterPoints(pts, 8).size(), 1);
        QCOMPARE(clusterPoints(pts, 8)[0].count, 2);
        QCOMPARE(clusterPoints(pts, 20).size(), 2);
        // far apart stays apart even at world zoom 3 (80 px cells)
        const QList<GeoPoint> far{{48.7, 9.1, 1, 1}, {-33.9, 151.2, 2, 2}};
        QCOMPARE(clusterPoints(far, 3).size(), 2);
        QCOMPARE(clusterPoints(far, 0).size(), 2); // a 256 px world: 80 px cells still separate Europe and Australia
    }
    void antimeridianIsHandled()
    {
        const QList<GeoPoint> pts{{10, 179.9, 1, 1}, {10, -179.9, 2, 2}};
        const auto c = clusterPoints(pts, 3);
        QCOMPARE(c.size(), 1);
        QCOMPARE(c[0].count, 2);
        QVERIFY(qAbs(qAbs(c[0].lon) - 180.0) < 0.5); // the centroid sits at the seam, not at 0°
        QCOMPARE(clusterPoints(pts, 18).size(), 2);
    }
    void polesAndInvalidPointsAreIgnoredOrClamped()
    {
        const double nan = std::nan("");
        const QList<GeoPoint> pts{{nan, 5, 1, 1}, {5, nan, 2, 1}, {91, 0, 3, 1}, {-91, 0, 4, 1}, {0, 181, 5, 1}, {0, -181, 6, 1}, {0, 0, 7, 1} /* "null island" = no GPS */,
                                  {90, 10, 8, 1}, {-90, 10, 9, 1}, {45, 45, 10, 1}, {std::numeric_limits<double>::infinity(), 1, 11, 1}};
        const auto c = clusterPoints(pts, 5);
        QSet<qint64> shown;
        for (const auto &cl : c) {
            for (const qint64 id : cl.mediaIds) {
                shown.insert(id);
            }
        }
        QCOMPARE(shown, (QSet<qint64>{8, 9, 10})); // the poles are valid and clamped for the projection
        QVERIFY(clusterPoints({}, 5).isEmpty());
    }
    void clusterHasCentroidCountAndNewestCover()
    {
        const QList<GeoPoint> pts{{48.0, 9.0, 1, 100}, {48.0, 9.002, 2, 300}, {48.002, 9.0, 3, 200}};
        const auto c = clusterPoints(pts, 6);
        QCOMPARE(c.size(), 1);
        QCOMPARE(c[0].count, 3);
        QCOMPARE(c[0].coverMediaId, qint64(2)); // newest
        QVERIFY(qAbs(c[0].lat - 48.00067) < 0.001);
        QVERIFY(qAbs(c[0].lon - 9.00067) < 0.001);
        QCOMPARE(c[0].mediaIds.size(), 3);
        const auto single = clusterPoints({{48.123456, 9.654321, 7, 1}}, 10);
        QCOMPARE(single[0].lat, 48.123456); // a lone point keeps its exact position
        QCOMPARE(single[0].lon, 9.654321);
    }
    void identicalCoordinatesStayTogether()
    {
        QList<GeoPoint> pts;
        for (int i = 0; i < 12; ++i) {
            pts.append({48.1, 9.1, qint64(i + 1), qint64(i)});
        }
        for (const double zoom : {2.0, 10.0, 19.0, 22.0}) {
            const auto c = clusterPoints(pts, zoom);
            QCOMPARE(c.size(), 1);
            QCOMPARE(c[0].count, 12);
        }
    }
    void orderDoesNotMatterForSeparatedGroups()
    {
        std::mt19937 g(3);
        QList<GeoPoint> pts;
        qint64 id = 0;
        for (const auto &centre : {QPointF(48, 9), QPointF(-20, 100), QPointF(60, -120)}) {
            for (int i = 0; i < 30; ++i) {
                pts.append({centre.x() + (g() % 100) / 100000.0, centre.y() + (g() % 100) / 100000.0, ++id, id});
            }
        }
        QList<int> counts;
        for (int run = 0; run < 3; ++run) {
            std::shuffle(pts.begin(), pts.end(), g);
            counts << clusterPoints(pts, 10).size();
        }
        QCOMPARE(counts, (QList<int>{3, 3, 3}));
    }
    void performanceFiftyThousandPoints()
    {
        std::mt19937 g(1);
        std::uniform_real_distribution<double> lat(-60, 70), lon(-170, 170);
        QList<GeoPoint> pts;
        for (int i = 0; i < 50000; ++i) {
            pts.append({lat(g), lon(g), qint64(i + 1), qint64(i)});
        }
        QElapsedTimer t;
        t.start();
        const auto c = clusterPoints(pts, 4);
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 200, qPrintable(QString("%1 ms").arg(ms)));
        int total = 0;
        for (const auto &cl : c) {
            total += cl.count;
        }
        QCOMPARE(total, 50000);
    }
};

QTEST_GUILESS_MAIN(tst_MapClustering)
#include "tst_mapclustering.moc"
