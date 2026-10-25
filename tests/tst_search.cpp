#include <QElapsedTimer>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include "AnalysisState.h"
#include "Database.h"
#include "FaceRepository.h"
#include "MediaRepository.h"
#include "SearchIndex.h"
#include "TagRepository.h"

class tst_Search : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    SearchIndex index{0.5};

    qint64 add(const QString &name, qint64 smartMs = 1'700'000'000'000)
    {
        MediaRecord r;
        r.path = "/x/" + name;
        r.folder = "/x";
        r.name = name;
        r.mtimeMs = smartMs;
        r.smartMs = smartMs;
        r.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(r);
        return id;
    }
    QList<qint64> find(const QString &text, std::function<void(SearchQuery &)> tweak = {})
    {
        SearchQuery q;
        q.text = text;
        if (tweak) {
            tweak(q);
        }
        return index.search(q);
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("s%1.db").arg(++counter)))); }

    void findsByNameTagPersonOcr()
    {
        const qint64 a = add("sunset_beach.jpg");
        const qint64 b = add("img2.jpg");
        const qint64 c = add("img3.jpg");
        const qint64 d = add("img4.jpg");
        TagRepository().addManual({b}, "Wanderung");
        const qint64 person = FaceRepository().createPerson("v");
        FaceRecord f;
        f.embedding = QByteArray(4, 'x');
        f.version = "v";
        FaceRepository().assignFace(FaceRepository().addFaces(c, {f})[0], person);
        FaceRepository().rename(person, "Oma Erna");
        AnalysisState().setOcrText(d, "Fahrplan Bahnhof");
        index.reindexAll();
        QCOMPARE(find("sunset"), QList<qint64>{a});
        QCOMPARE(find("wanderung"), QList<qint64>{b});
        QCOMPARE(find("erna"), QList<qint64>{c});
        QCOMPARE(find("bahnhof"), QList<qint64>{d});
        QCOMPARE(find("oma erna").size(), 1); // all words must match
        QCOMPARE(find("oma bahnhof").size(), 0);
    }
    void umlautsAndAccentsMatchLoosely()
    {
        const qint64 a = add("a.jpg"), b = add("b.jpg");
        AnalysisState().setOcrText(a, "Prüfung über den Wolken");
        AnalysisState().setOcrText(b, "Un café crème");
        index.reindexAll();
        QCOMPARE(find("uber"), QList<qint64>{a});
        QCOMPARE(find("pruf"), QList<qint64>{a});
        QCOMPARE(find("CAFE"), QList<qint64>{b});
        QCOMPARE(find("über"), QList<qint64>{a});
        QCOMPARE(find("creme"), QList<qint64>{b});
    }
    void prefixSearchOnTheLastWord()
    {
        const qint64 a = add("a.jpg");
        AnalysisState().setOcrText(a, "Geburtstag Feier");
        index.reindexAll();
        QCOMPARE(find("geburt"), QList<qint64>{a});       // typing in progress
        QCOMPARE(find("geburtstag fei"), QList<qint64>{a});
        QCOMPARE(find("gebur feier").size(), 0);          // only the last word is a prefix
    }
    void ftsSyntaxIsNeutralised()
    {
        const qint64 a = add("a.jpg");
        AnalysisState().setOcrText(a, "this OR that near the sea -x (a");
        index.reindexAll();
        for (const QString &evil : {QString("\""), QString("*"), QString("OR"), QString("-x"), QString("(a"), QString("NEAR"), QString("\"\" OR \"x"),
                                    QString("a AND"), QString("NOT"), QString("col:val"), QString("^a"), QString("{name}: a"), QString("a'; DROP TABLE media;--"),
                                    QString("()"), QString("+ - * \" ( )")}) {
            find(evil); // must not throw or return an SQL error
            QVERIFY2(Database::connection().isOpen(), qPrintable(evil));
        }
        QCOMPARE(find("this or that"), QList<qint64>{a}); // the words are searched, not interpreted
        QCOMPARE(find("(a"), QList<qint64>{a});
        QCOMPARE(find("-x"), QList<qint64>{a});
        QCOMPARE(find("a'; DROP TABLE media;--").size(), 0);
        QCOMPARE(MediaRepository().list(SortMode::Name, MediaFilter{}).size(), 1);
    }
    void emptyQueryReturnsNothingNotEverything()
    {
        add("a.jpg");
        index.reindexAll();
        QVERIFY(find("").isEmpty());
        QVERIFY(find("   ").isEmpty());
        QVERIFY(find("\"*()-").isEmpty());
    }
    void filtersSwitchFieldsOff()
    {
        const qint64 a = add("hund.jpg"), b = add("b.jpg");
        TagRepository().addManual({a}, "hund");
        AnalysisState().setOcrText(b, "Hund im Park");
        index.reindexAll();
        QCOMPARE(find("hund").size(), 2);
        QCOMPARE(find("hund", [](SearchQuery &q) { q.useTags = false; q.useName = false; }), QList<qint64>{b});
        QCOMPARE(find("hund", [](SearchQuery &q) { q.useOcr = false; }), QList<qint64>{a});
        QCOMPARE(find("hund", [](SearchQuery &q) { q.useOcr = q.useTags = q.useName = q.usePeople = false; }).size(), 0); // nothing to search in
    }
    void dateRange()
    {
        const QDate jan(2024, 1, 15), mar(2024, 3, 15);
        const qint64 a = add("hund1.jpg", QDateTime(jan, QTime(12, 0), QTimeZone::UTC).toMSecsSinceEpoch());
        const qint64 b = add("hund2.jpg", QDateTime(mar, QTime(12, 0), QTimeZone::UTC).toMSecsSinceEpoch());
        index.reindexAll();
        QCOMPARE(find("hund").size(), 2);
        QCOMPARE(find("hund", [&](SearchQuery &q) { q.from = QDate(2024, 2, 1); }), QList<qint64>{b});
        QCOMPARE(find("hund", [&](SearchQuery &q) { q.to = QDate(2024, 2, 1); }), QList<qint64>{a});
        QCOMPARE(find("hund", [&](SearchQuery &q) { q.from = jan; q.to = jan; }), QList<qint64>{a}); // both ends inclusive, whole days
        QCOMPARE(find("hund", [&](SearchQuery &q) { q.from = mar; q.to = jan; }).size(), 0);
    }
    void deleteRemovesFromIndex()
    {
        const qint64 a = add("hund.jpg");
        index.reindexAll();
        QCOMPARE(find("hund"), QList<qint64>{a});
        MediaRepository().removeByPaths({"/x/hund.jpg"});
        QVERIFY(find("hund").isEmpty());          // never returned, even before cleaning up
        index.syncMissing();
        QSqlQuery q(Database::connection());
        q.exec("SELECT COUNT(*) FROM search_fts");
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toInt(), 0);
        const qint64 b = add("katze.jpg");
        index.reindexMedia(b);
        index.remove(b);
        q.exec("SELECT COUNT(*) FROM search_fts");
        q.next();
        QCOMPARE(q.value(0).toInt(), 0);
    }
    void autoTagsOnlyAboveMinConfidence()
    {
        const qint64 a = add("a.jpg");
        MediaTag strong, weak;
        strong.name = "hund";
        strong.source = TagSource::Auto;
        strong.confidence = 0.8;
        weak.name = "katze";
        weak.source = TagSource::Auto;
        weak.confidence = 0.3;
        TagRepository().replaceAuto(a, {strong, weak});
        index.reindexMedia(a);
        QCOMPARE(find("hund"), QList<qint64>{a});
        QVERIFY(find("katze").isEmpty());
        SearchIndex lax(0.2);
        lax.reindexMedia(a);
        SearchQuery q;
        q.text = "katze";
        QCOMPARE(lax.search(q), QList<qint64>{a});
    }
    void syncMissingIndexesNewRows()
    {
        const qint64 a = add("hund.jpg");
        QVERIFY(find("hund").isEmpty()); // not indexed yet
        index.syncMissing();
        QCOMPARE(find("hund"), QList<qint64>{a});
    }
    void tenThousandRowsStayFast()
    {
        QSqlDatabase db = Database::connection();
        db.transaction();
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO media(path, folder, name, size, mtime_ms, ctime_ms, birth_ms, smart_ms, media_type) VALUES (?, '/x', ?, 1, 1, 1, 1, ?, 0)");
        for (int i = 0; i < 10000; ++i) {
            ins.addBindValue(QString("/x/img_%1.jpg").arg(i));
            ins.addBindValue(QString("img_%1.jpg").arg(i));
            ins.addBindValue(qint64(1700000000000) + i);
            QVERIFY(ins.exec());
        }
        db.commit();
        AnalysisState().setOcrText(MediaRepository().list(SortMode::Name, MediaFilter{}).first().id, "Nadelöhr");
        QElapsedTimer t;
        t.start();
        index.reindexAll();
        const qint64 build = t.elapsed();
        t.restart();
        const auto hits = find("nadelohr");
        const qint64 search = t.elapsed();
        QCOMPARE(hits.size(), 1);
        QVERIFY2(search < 100, qPrintable(QString("search took %1 ms").arg(search)));
        QCOMPARE(find("img_5").size() > 0, true);
        qInfo() << "index build" << build << "ms, search" << search << "ms for 10000 rows";
    }
    void reindexAllMatchesIncremental()
    {
        QList<qint64> ids;
        for (int i = 0; i < 20; ++i) {
            ids << add(QString("bild%1.jpg").arg(i));
            AnalysisState().setOcrText(ids.last(), QString("Text %1 Würfel").arg(i));
            if (i % 3 == 0) {
                TagRepository().addManual({ids.last()}, "drittel");
            }
        }
        for (const qint64 id : ids) {
            index.reindexMedia(id);
        }
        auto snapshot = [&] {
            QStringList out;
            for (const QString &w : {QString("drittel"), QString("wurfel"), QString("bild7"), QString("text 12")}) {
                out << w + ":" + QString::number(find(w).size());
            }
            return out;
        };
        const QStringList incremental = snapshot();
        index.reindexAll();
        QCOMPARE(snapshot(), incremental);
        QCOMPARE(incremental[0], QString("drittel:7"));
        QCOMPARE(incremental[1], QString("wurfel:20"));
    }
    void reusedIdsAndRenamedRowsAreReindexed()
    {
        add("alt.jpg");
        index.syncMissing();
        QCOMPARE(find("alt").size(), 1);
        MediaRepository().removeByPaths({"/x/alt.jpg"});
        const qint64 neu = add("neu.jpg"); // SQLite hands out the freed id again
        index.syncMissing();
        QVERIFY(find("alt").isEmpty());
        QCOMPARE(find("neu"), QList<qint64>{neu});
        // the same path under a new name (file replaced) is looked at again
        MediaRecord r = *MediaRepository().get(neu);
        r.name = "umbenannt.jpg";
        MediaRepository().upsert(r);
        index.syncMissing();
        QCOMPARE(find("umbenannt"), QList<qint64>{neu});
        QVERIFY(find("neu").isEmpty());
    }
    void syncMissingIsNotQuadratic()
    {
        QSqlDatabase db = Database::connection();
        db.transaction();
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO media(path, folder, name, size, mtime_ms, ctime_ms, birth_ms, smart_ms, media_type) VALUES (?, '/x', ?, 1, 1, 1, 1, 1, 0)");
        for (int i = 0; i < 20000; ++i) {
            ins.addBindValue(QString("/x/q_%1.jpg").arg(i));
            ins.addBindValue(QString("q_%1.jpg").arg(i));
            QVERIFY(ins.exec());
        }
        db.commit();
        QElapsedTimer t;
        t.start();
        index.syncMissing();
        QVERIFY2(t.elapsed() < 20000, qPrintable(QString("syncMissing took %1 ms").arg(t.elapsed())));
        QCOMPARE(find("q 19999").size(), 1);
    }
    void resultsFollowTheSortMode()
    {
        const qint64 old = add("hund_a.jpg", 1'000'000'000'000);
        const qint64 young = add("hund_b.jpg", 1'700'000'000'000);
        index.reindexAll();
        QCOMPARE(find("hund", [](SearchQuery &q) { q.sort = SortMode::Smart; }), (QList<qint64>{young, old})); // newest first
        QCOMPARE(find("hund", [](SearchQuery &q) { q.sort = SortMode::Name; }), (QList<qint64>{old, young}));
    }
};

QTEST_GUILESS_MAIN(tst_Search)
#include "tst_search.moc"
