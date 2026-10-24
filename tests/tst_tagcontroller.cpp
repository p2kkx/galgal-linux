#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "MediaRepository.h"
#include "TagController.h"
#include "TagRepository.h"

class tst_TagController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    TagRepository tags;

    qint64 add(const QString &name)
    {
        MediaRecord r;
        r.path = work.filePath(name);
        r.folder = work.path();
        r.name = name;
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static QStringList queued()
    {
        QStringList out;
        QSqlQuery q(Database::connection());
        q.exec("SELECT media_path FROM write_queue ORDER BY media_path");
        while (q.next()) {
            out << q.value(0).toString();
        }
        return out;
    }
    QList<qint64> addMany(int n, const QString &ext = "jpg")
    {
        QList<qint64> ids;
        for (int i = 0; i < n; ++i) {
            ids << add(QString("m%1.%2").arg(i).arg(ext));
        }
        return ids;
    }

private Q_SLOTS:
    void init() { QVERIFY(Database::open(work.filePath(QString("c%1.db").arg(++counter)))); }

    void addTagsSplitsOnSemicolonAndQueues()
    {
        TagController c;
        QSignalSpy changed(&c, &TagController::tagsChanged);
        const auto ids = addMany(3);
        c.addTags(ids, "Urlaub; Oma");
        for (qint64 id : ids) {
            QCOMPARE(c.tagsOf(id).size(), 2);
        }
        QCOMPARE(queued().size(), 3);
        QVERIFY(changed.size() >= 1);
        const QVariantMap first = c.tagsOf(ids[0])[0].toMap();
        QCOMPARE(first["name"].toString(), QString("Oma"));
        QCOMPARE(first["source"].toInt(), 0);
    }
    void heicIsNotQueued()
    {
        TagController c;
        const auto ids = addMany(2, "heic");
        c.addTags(ids, "Urlaub");
        QCOMPARE(c.tagsOf(ids[0]).size(), 1); // database has it
        QVERIFY(queued().isEmpty());
        QVERIFY(!c.canWriteToFile(ids[0]));
        QVERIFY(c.canWriteToFile(add("x.jpg")));
    }
    void settingOffDoesNotQueue()
    {
        TagController c;
        c.setWriteToFiles(false);
        const auto ids = addMany(2);
        c.addTags(ids, "Urlaub");
        QCOMPARE(c.tagsOf(ids[0]).size(), 1);
        QVERIFY(queued().isEmpty());
        QVERIFY(!c.canWriteToFile(ids[0]));
    }
    void removeQueuesAndDropsOrphanTag()
    {
        TagController c;
        const auto ids = addMany(2);
        c.addTags(ids, "Urlaub");
        QVERIFY(QSqlQuery(Database::connection()).exec("DELETE FROM write_queue"));
        c.removeTag({ids[0]}, "urlaub");
        QVERIFY(c.tagsOf(ids[0]).isEmpty());
        QCOMPARE(c.tagsOf(ids[1]).size(), 1);
        QCOMPARE(queued().size(), 1);
        c.removeTag({ids[1]}, "Urlaub");
        QVERIFY(c.suggest("U").isEmpty());
    }
    void renameQueuesAllAffected()
    {
        TagController c;
        const auto ids = addMany(40);
        c.addTags(ids, "Urlaub");
        QVERIFY(QSqlQuery(Database::connection()).exec("DELETE FROM write_queue"));
        c.renameTag("Urlaub", "Ferien");
        QCOMPARE(queued().size(), 40);
        QCOMPARE(c.tagsOf(ids[7])[0].toMap()["name"].toString(), QString("Ferien"));
        QCOMPARE(c.suggest("Fe"), QStringList{"Ferien"});
    }
    void mergeKeepsHigherConfidence()
    {
        TagController c;
        const auto ids = addMany(2);
        tags.replaceAuto(ids[0], {{"Katze", {}, TagSource::Auto, 0.3, "1"}, {"Tier", {}, TagSource::Auto, 0.9, "1"}});
        tags.replaceAuto(ids[1], {{"Katze", {}, TagSource::Auto, 0.6, "1"}});
        c.renameTag("Katze", "Tier");
        const QVariantMap a = c.tagsOf(ids[0])[0].toMap();
        QCOMPARE(c.tagsOf(ids[0]).size(), 1);
        QCOMPARE(a["name"].toString(), QString("Tier"));
        QVERIFY(qAbs(a["confidence"].toDouble() - 0.9) < 1e-9);
        QCOMPARE(a["source"].toInt(), 1);
        QVERIFY(qAbs(c.tagsOf(ids[1])[0].toMap()["confidence"].toDouble() - 0.6) < 1e-9);
    }
    void tagCountsAreExposed()
    {
        TagController c;
        const auto ids = addMany(3);
        c.addTags({ids[0], ids[1]}, "Oma");
        c.addTags({ids[2]}, "Hund");
        tags.replaceAuto(ids[2], {{"Oma", {}, TagSource::Auto, 0.2, "1"}});
        QVariantList all = c.tagCounts(0.5); // the 0.2 auto tag does not count
        QCOMPARE(all.size(), 2);
        QCOMPARE(all[0].toMap()["name"].toString(), QString("Oma"));
        QCOMPARE(all[0].toMap()["count"].toInt(), 2);
        QVERIFY(all[0].toMap()["sampleMediaId"].toLongLong() > 0);
        QCOMPARE(all[1].toMap()["name"].toString(), QString("Hund"));
    }
    void colorIsStored()
    {
        TagController c;
        const auto ids = addMany(1);
        c.addTags(ids, "Oma");
        c.setColor("Oma", "#336699");
        QCOMPARE(c.tagsOf(ids[0])[0].toMap()["color"].toString(), QString("#336699"));
    }
};

QTEST_GUILESS_MAIN(tst_TagController)
#include "tst_tagcontroller.moc"
