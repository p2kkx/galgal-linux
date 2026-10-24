#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <atomic>
#include <exiv2/exiv2.hpp>

#include "Database.h"
#include "MediaRepository.h"
#include "TagRepository.h"
#include "WriteQueue.h"
#include "XmpTags.h"

class tst_WriteQueue : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    TagRepository tags;

    struct Row {
        int attempts = -1;
        qint64 nextTry = 0;
        QString error;
    };

    static QByteArray hash(const QString &p)
    {
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
    }
    static int rowCount()
    {
        QSqlQuery q(Database::connection());
        q.exec("SELECT COUNT(*) FROM write_queue");
        q.next();
        return q.value(0).toInt();
    }
    static Row rowOf(const QString &path)
    {
        QSqlQuery q(Database::connection());
        q.prepare("SELECT attempts, next_try_ms, last_error FROM write_queue WHERE media_path = ?");
        q.addBindValue(path);
        Row r;
        if (q.exec() && q.next()) {
            r.attempts = q.value(0).toInt();
            r.nextTry = q.value(1).toLongLong();
            r.error = q.value(2).toString();
        }
        return r;
    }
    // Real file plus index row
    QString addFile(const QString &name, const QStringList &manual = {})
    {
        const QString p = work.filePath(name);
        if (name.endsWith(".jpg") || name.endsWith(".png")) {
            QImage img(30, 20, QImage::Format_RGB32);
            img.fill(Qt::blue);
            Q_ASSERT(img.save(p));
        } else {
            QFile f(p);
            f.open(QIODevice::WriteOnly);
            f.write("data");
        }
        MediaRecord r;
        r.path = p;
        r.folder = work.path();
        r.name = name;
        r.type = MediaType::Photo;
        const qint64 id = MediaRepository().upsert(r);
        tags.replaceManual(id, manual);
        return p;
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(Database::open(work.filePath(QString("q%1.db").arg(++counter))));
        QCoreApplication::setApplicationVersion("9.9");
    }

    void enqueueCoalesces()
    {
        WriteQueue::enqueue({"/x/a.jpg", "/x/b.jpg"});
        WriteQueue::enqueue({"/x/a.jpg"});
        QCOMPARE(rowCount(), 2);
        WriteQueue q;
        QCOMPARE(q.pendingCount(), 2);
        QCOMPARE(q.parkedCount(), 0);
    }
    void writesCurrentDbStateAndDeletesRow()
    {
        const QString p = addFile("a.jpg", {"Urlaub", "Oma"});
        WriteQueue q;
        WriteQueue::enqueue({p});
        QCOMPARE(q.processDue(0), 1);
        QCOMPARE(rowCount(), 0);
        auto d = XmpTags::read(p);
        QCOMPARE(XmpTags::manualTags(d).size(), 2);
        QCOMPARE(d.galgalTags[0].appVersion, QString("9.9"));
        // the database state at processing time counts, not at enqueue time
        const qint64 id = MediaRepository().byFolderPrefix(work.path()).value(p).id;
        tags.replaceManual(id, {"Oma"});
        WriteQueue::enqueue({p});
        QCOMPARE(q.processDue(0), 1);
        QCOMPARE(XmpTags::manualTags(XmpTags::read(p)), QStringList{"Oma"});
    }
    void readOnlyIsRetriedThenParked()
    {
        const QString p = addFile("ro.jpg", {"Oma"});
        QVERIFY(QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        const QByteArray before = hash(p);
        WriteQueue q;
        WriteQueue::enqueue({p});
        qint64 now = 1'000'000;
        QCOMPARE(q.processDue(now), 1);
        Row r = rowOf(p);
        QCOMPARE(r.attempts, 1);
        QVERIFY(r.nextTry > now);
        QVERIFY(!r.error.isEmpty());
        QCOMPARE(q.processDue(now + 1000), 0); // not due yet
        QCOMPARE(rowOf(p).attempts, 1);
        QCOMPARE(q.pendingCount(), 1);
        for (int i = 2; i <= WriteQueue::kMaxAttempts; ++i) {
            now += 10LL * 3600 * 1000;
            QCOMPARE(q.processDue(now), 1);
            QCOMPARE(rowOf(p).attempts, i);
        }
        QCOMPARE(q.parkedCount(), 1);
        QCOMPARE(q.pendingCount(), 0);
        QCOMPARE(q.processDue(now + 1000LL * 3600 * 24 * 365 * 100), 0);
        QCOMPARE(hash(p), before);
        // a new change to the same file gives it a fresh start
        WriteQueue::enqueue({p});
        QCOMPARE(q.parkedCount(), 0);
        QCOMPARE(q.pendingCount(), 1);
    }
    void unsupportedIsDroppedNotRetried()
    {
        const QString p = addFile("x.heic", {"Oma"});
        WriteQueue q;
        QSignalSpy spy(&q, &WriteQueue::unsupported);
        WriteQueue::enqueue({p});
        QCOMPARE(q.processDue(0), 1);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy[0][0].toString(), p);
        QCOMPARE(rowCount(), 0);
    }
    void vanishedMediaDropsRow()
    {
        WriteQueue q;
        WriteQueue::enqueue({work.filePath("not-indexed.jpg")});
        QCOMPARE(q.processDue(0), 1);
        QCOMPARE(rowCount(), 0);
    }
    void survivesRestart()
    {
        const QString p = addFile("r.png", {"Oma"});
        {
            WriteQueue first;
            WriteQueue::enqueue({p});
        }
        QCOMPARE(rowCount(), 1);
        WriteQueue second;
        QCOMPARE(second.pendingCount(), 1);
        QCOMPARE(second.processDue(0), 1);
        QCOMPARE(XmpTags::manualTags(XmpTags::read(p)), QStringList{"Oma"});
    }
    void enqueueWhileWritingIsNotLost()
    {
        const QString p = addFile("lost.jpg", {"Urlaub"});
        const qint64 id = MediaRepository().byFolderPrefix(work.path()).value(p).id;
        WriteQueue q;
        WriteQueue::enqueue({p});
        // while the worker has written the file, the user adds another tag and enqueues again
        WriteQueue::testHookAfterWrite = [&](const QString &) {
            WriteQueue::testHookAfterWrite = nullptr;
            tags.addManual({id}, "2024");
            WriteQueue::enqueue({p});
        };
        QCOMPARE(q.processDue(0), 1);
        QCOMPARE(rowCount(), 1); // the newer request is still open
        QCOMPARE(q.processDue(0), 1);
        QCOMPARE(rowCount(), 0);
        QCOMPARE(XmpTags::manualTags(XmpTags::read(p)).size(), 2);
    }
    void removedAutoTagsDisappearFromTheFile()
    {
        const QString p = addFile("auto.jpg", {"Oma"});
        const qint64 id = MediaRepository().byFolderPrefix(work.path()).value(p).id;
        tags.replaceAuto(id, {{"Strand", {}, TagSource::Auto, 0.8, "1"}, {"Katze", {}, TagSource::Auto, 0.6, "1"}});
        WriteQueue q;
        WriteQueue::enqueue({p});
        QCOMPARE(q.processDue(0), 1);
        // the file only carries manual tags and the database's own automatic ones if they were there before: none yet
        tags.remove({id}, "Strand", TagSource::Auto); // user removes it
        {
            // simulate a phone-written file that has both labels
            auto image = Exiv2::ImageFactory::open(p.toStdString());
            image->readMetadata();
            Exiv2::XmpData &x = image->xmpData();
            x["Xmp.galgal.Tags[2]/galgal:Label"] = "Strand";
            x["Xmp.galgal.Tags[2]/galgal:Confidence"] = "0.8";
            x["Xmp.galgal.Tags[3]/galgal:Label"] = "Katze";
            x["Xmp.galgal.Tags[3]/galgal:Confidence"] = "0.6";
            image->writeMetadata();
        }
        WriteQueue::enqueue({p});
        QCOMPARE(q.processDue(0), 1);
        QStringList labels;
        for (const auto &t : XmpTags::read(p).galgalTags) {
            labels << t.label;
        }
        labels.sort();
        QCOMPARE(labels, (QStringList{"Katze", "Oma"})); // "Strand" is gone, "Katze" (still in the database) stays
    }
    void stopBetweenRowsLeavesTheRestQueued()
    {
        QStringList paths;
        for (int i = 0; i < 30; ++i) {
            paths << addFile(QString("s%1.jpg").arg(i), {"Oma"});
        }
        WriteQueue q;
        std::atomic_bool fired{false};
        WriteQueue::testHookAfterWrite = [&](const QString &) {
            WriteQueue::testHookAfterWrite = nullptr;
            q.requestStop(); // the app is closing while the worker is busy
            fired = true;
        };
        q.start();
        WriteQueue::enqueue(paths);
        QTRY_VERIFY_WITH_TIMEOUT(fired.load(), 10000);
        q.stop();
        QVERIFY(q.pendingCount() > 0); // not all 30 were written before the worker noticed
        QVERIFY(q.pendingCount() < 30);
        // a restart picks the rest up
        QCOMPARE(q.processDue(QDateTime::currentMSecsSinceEpoch()), q.pendingCount());
        QCOMPARE(rowCount(), 0);
    }
    void workerThreadDrainsQueue()
    {
        QStringList paths;
        for (int i = 0; i < 20; ++i) {
            paths << addFile(QString("w%1.jpg").arg(i), {"Urlaub", QString("Nr%1").arg(i)});
        }
        WriteQueue q;
        int idles = 0;
        QObject::connect(&q, &WriteQueue::idle, &q, [&] { ++idles; }, Qt::QueuedConnection);
        q.start();
        WriteQueue::enqueue(paths);
        QTRY_VERIFY_WITH_TIMEOUT(idles > 0, 20000);
        QCOMPARE(rowCount(), 0);
        for (int i = 0; i < paths.size(); ++i) {
            QCOMPARE(XmpTags::manualTags(XmpTags::read(paths[i])).size(), 2);
        }
        QElapsedTimer t;
        t.start();
        q.stop();
        QVERIFY(t.elapsed() < 2000);
        q.stop(); // second stop is harmless
    }
};

QTEST_GUILESS_MAIN(tst_WriteQueue)
#include "tst_writequeue.moc"
