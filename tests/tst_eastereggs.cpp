#include <QDateTime>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "EasterEggController.h"
#include "KonamiDetector.h"
#include "MediaRepository.h"
#include "ShuffleQueue.h"

class tst_EasterEggs : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    qint64 add(const QString &name, const QDateTime &when, MediaType type = MediaType::Photo, const QString &folder = "/x")
    {
        MediaRecord r;
        r.path = folder + "/" + name;
        r.folder = folder;
        r.name = name;
        r.mtimeMs = 1000;
        r.smartMs = when.toMSecsSinceEpoch();
        r.type = type;
        return MediaRepository().upsert(r);
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("e%1.db").arg(++counter)))); }

    void luckyWheelPicksSevenDistinctFromTheCurrentView()
    {
        EasterEggController c;
        QList<qint64> ids;
        for (int i = 1; i <= 50; ++i) {
            ids << i;
        }
        for (int run = 0; run < 20; ++run) {
            const QList<qint64> pick = c.pickRandom(ids, 7);
            QCOMPARE(pick.size(), 7);
            QCOMPARE(QSet<qint64>(pick.begin(), pick.end()).size(), 7);
            for (const qint64 id : pick) {
                QVERIFY(ids.contains(id));
            }
        }
        QCOMPARE(c.pickRandom({1, 2, 3}, 7).size(), 3); // fewer than seven: all of them
        QVERIFY(c.pickRandom({}, 7).isEmpty());
        QVERIFY(c.pickRandom(ids, 0).isEmpty());
        // not always the same seven
        QSet<QList<qint64>> variants;
        for (int run = 0; run < 10; ++run) {
            variants.insert(c.pickRandom(ids, 7));
        }
        QVERIFY(variants.size() > 1);
    }
    void shuffleNeverRepeatsUntilEverythingWasSeen()
    {
        ShuffleQueue q({10, 20, 30, 40, 50});
        QCOMPARE(q.next() * 0, qint64(0)); // draws one
        QSet<qint64> firstCycle;
        ShuffleQueue q2({10, 20, 30, 40, 50}, 7);
        qint64 last = 0;
        for (int cycle = 0; cycle < 6; ++cycle) {
            QSet<qint64> seen;
            for (int i = 0; i < 5; ++i) {
                const qint64 id = q2.next();
                QVERIFY2(!seen.contains(id), "repeat inside a cycle");
                seen.insert(id);
                if (i == 0 && cycle > 0) {
                    QVERIFY2(id != last, "same picture twice in a row across the cycle border");
                }
                last = id;
            }
            QCOMPARE(seen.size(), 5);
        }
        ShuffleQueue single({42});
        QCOMPARE(single.next(), qint64(42));
        QCOMPARE(single.next(), qint64(42));
        ShuffleQueue none({});
        QCOMPARE(none.next(), qint64(0));
    }
    void dayFilmUsesOnlyThatDay()
    {
        const QDate day(2024, 5, 17);
        const qint64 late = add("late.jpg", QDateTime(day, QTime(21, 0)));
        const qint64 early = add("early.jpg", QDateTime(day, QTime(6, 30)));
        const qint64 noon = add("noon.jpg", QDateTime(day, QTime(12, 0)));
        add("video.mp4", QDateTime(day, QTime(9, 0)), MediaType::Video);
        add("yesterday.jpg", QDateTime(day.addDays(-1), QTime(23, 59)));
        add("tomorrow.jpg", QDateTime(day.addDays(1), QTime(0, 0)));
        EasterEggController c;
        QCOMPARE(c.dayFilm(noon), (QList<qint64>{early, noon, late})); // photos only, in the order they were taken
        QVERIFY(c.dayFilm(999999).isEmpty());
    }
    void dayFilmSkipsExcludedAndHiddenFolders()
    {
        const QDate day(2024, 5, 17);
        const qint64 shown = add("a.jpg", QDateTime(day, QTime(10, 0)), MediaType::Photo, "/pics/ok");
        add("b.jpg", QDateTime(day, QTime(11, 0)), MediaType::Photo, "/pics/private/sub");
        add("c.jpg", QDateTime(day, QTime(12, 0)), MediaType::Photo, "/pics/.hidden");
        EasterEggController c;
        QCOMPARE(c.dayFilm(shown, {"/pics/private"}), (QList<qint64>{shown}));
        QCOMPARE(c.dayFilm(shown, {}).size(), 2); // hidden folders never, the excluded one only when it is listed
    }
    void konamiSequenceDetectorAcceptsExactSequenceOnly()
    {
        const QList<int> code{Qt::Key_Up, Qt::Key_Up, Qt::Key_Down, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right, Qt::Key_Left, Qt::Key_Right, Qt::Key_B, Qt::Key_A};
        KonamiDetector d;
        for (int i = 0; i < code.size() - 1; ++i) {
            QVERIFY(!d.feed(code[i]));
        }
        QVERIFY(d.feed(code.last()));
        QVERIFY(!d.feed(Qt::Key_Up)); // starts over after success
        // a wrong key resets
        KonamiDetector e;
        e.feed(Qt::Key_Up);
        e.feed(Qt::Key_Up);
        e.feed(Qt::Key_Down);
        QVERIFY(!e.feed(Qt::Key_Left)); // wrong here
        for (int i = 0; i < code.size() - 1; ++i) {
            QVERIFY(!e.feed(code[i]));
        }
        QVERIFY(e.feed(code.last())); // the full sequence afterwards works
        // the first key of the code is also a valid start after a mistake (Up Up Up Down …)
        KonamiDetector f;
        f.feed(Qt::Key_Up);
        f.feed(Qt::Key_Up);
        f.feed(Qt::Key_Up);
        for (int i = 2; i < code.size() - 1; ++i) {
            QVERIFY(!f.feed(code[i]));
        }
        QVERIFY(f.feed(code.last()));
        // letters ignore case via the key code, other keys never complete
        KonamiDetector g;
        for (int i = 0; i < 40; ++i) {
            QVERIFY(!g.feed(Qt::Key_X));
        }
    }
    void eggsCanBeSwitchedOff()
    {
        EasterEggController c;
        QVERIFY(c.enabled());
        c.setEnabled(false);
        QVERIFY(c.pickRandom({1, 2, 3}, 2).isEmpty());
        QVERIFY(c.dayFilm(1).isEmpty());
        QVERIFY(!c.feedKey(Qt::Key_Up));
        c.setEnabled(true);
        QCOMPARE(c.pickRandom({1, 2, 3}, 2).size(), 2);
    }
};

QTEST_GUILESS_MAIN(tst_EasterEggs)
#include "tst_eastereggs.moc"
