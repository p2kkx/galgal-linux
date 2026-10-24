#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "MediaRepository.h"
#include "TagRepository.h"

static qint64 addMedia(const QString &path)
{
    MediaRecord r;
    r.path = path;
    r.folder = QFileInfo(path).path();
    r.name = QFileInfo(path).fileName();
    r.type = MediaType::Photo;
    return MediaRepository().upsert(r);
}

static QStringList names(const QList<MediaTag> &tags, TagSource source)
{
    QStringList out;
    for (const auto &t : tags) {
        if (t.source == source) {
            out << t.name;
        }
    }
    out.sort();
    return out;
}

class tst_Tags : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    int dbCounter = 0;
    TagRepository repo;

private Q_SLOTS:
    void init() { QVERIFY(Database::open(dir.filePath(QString("t%1.db").arg(++dbCounter)))); }

    void splitAndNormalise()
    {
        QCOMPARE(TagRepository::splitInput(" Urlaub ; urlaub;;Oma "), (QStringList{"Urlaub", "Oma"}));
        const QString longName(300, 'x');
        QCOMPARE(TagRepository::splitInput(longName), QStringList{longName});
        QCOMPARE(TagRepository::splitInput("a&b;<c>"), (QStringList{"a&b", "<c>"}));
        QVERIFY(TagRepository::splitInput(" ; ").isEmpty());
    }
    void addManualIsCaseInsensitiveAndIdempotent()
    {
        const qint64 id = addMedia("/x/a.jpg");
        repo.addManual({id}, "Urlaub");
        repo.addManual({id}, "urlaub");
        const auto tags = repo.tagsOf(id);
        QCOMPARE(tags.size(), 1);
        QCOMPARE(tags[0].name, QString("Urlaub"));
        QCOMPARE(tags[0].source, TagSource::Manual);
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT COUNT(*) FROM tags"));
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toInt(), 1);
    }
    void removeOnlyTouchesGivenSource()
    {
        const qint64 id = addMedia("/x/a.jpg");
        repo.addManual({id}, "Hund");
        repo.replaceAuto(id, {{"Hund", {}, TagSource::Auto, 0.9, "1"}});
        // a manual and an auto entry for the same tag cannot coexist: manual wins
        QCOMPARE(repo.tagsOf(id).size(), 1);
        repo.remove({id}, "Hund", TagSource::Auto);
        QCOMPARE(names(repo.tagsOf(id), TagSource::Manual), QStringList{"Hund"});
        repo.remove({id}, "Hund");
        QVERIFY(repo.tagsOf(id).isEmpty());
        QVERIFY(repo.suggest("H").isEmpty()); // orphan tag is gone
    }
    void replaceManualKeepsAuto()
    {
        const qint64 id = addMedia("/x/a.jpg");
        repo.addManual({id}, "Oma");
        repo.replaceAuto(id, {{"Strand", {}, TagSource::Auto, 0.8, "1"}});
        repo.replaceManual(id, {});
        const auto tags = repo.tagsOf(id);
        QCOMPARE(tags.size(), 1);
        QCOMPARE(tags[0].name, QString("Strand"));
        QCOMPARE(tags[0].source, TagSource::Auto);
        QVERIFY(tags[0].confidence && qFuzzyCompare(*tags[0].confidence, 0.8));
        repo.replaceManual(id, {"A", "a", "B"});
        QCOMPARE(names(repo.tagsOf(id), TagSource::Manual), (QStringList{"A", "B"}));
    }
    void countsRespectMinConfidence()
    {
        const qint64 a = addMedia("/x/a.jpg");
        const qint64 b = addMedia("/x/b.jpg");
        repo.addManual({a}, "Oma");
        repo.replaceAuto(a, {{"Strand", {}, TagSource::Auto, 0.4, "1"}});
        repo.replaceAuto(b, {{"Strand", {}, TagSource::Auto, 0.9, "1"}, {"Oma", {}, TagSource::Auto, 0.1, "1"}});
        auto find = [](const QList<TagCount> &l, const QString &n) {
            for (const auto &c : l) {
                if (c.name == n) {
                    return c.count;
                }
            }
            return 0;
        };
        const auto all = repo.counts(0);
        QCOMPARE(find(all, "Strand"), 2);
        QCOMPARE(find(all, "Oma"), 2);
        const auto strict = repo.counts(0.5);
        QCOMPARE(find(strict, "Strand"), 1);
        QCOMPARE(find(strict, "Oma"), 1); // manual always counts, weak auto does not
    }
    void suggestIsPrefixCaseInsensitive()
    {
        const qint64 id = addMedia("/x/a.jpg");
        for (const auto &n : TagRepository::splitInput("Urlaub; urban; Oma")) {
            repo.addManual({id}, n);
        }
        QCOMPARE(repo.suggest("UR"), (QStringList{"urban", "Urlaub"}));
        QVERIFY(repo.suggest("zzz").isEmpty());
    }
    void renameMergesAndReturnsAffected()
    {
        const qint64 a = addMedia("/x/a.jpg");
        const qint64 b = addMedia("/x/b.jpg");
        repo.replaceAuto(a, {{"Katze", {}, TagSource::Auto, 0.3, "1"}, {"Tier", {}, TagSource::Auto, 0.9, "1"}});
        repo.replaceAuto(b, {{"Katze", {}, TagSource::Auto, 0.6, "1"}});
        const QList<qint64> affected = repo.rename("Katze", "Tier");
        QCOMPARE(QSet<qint64>(affected.begin(), affected.end()), (QSet<qint64>{a, b}));
        QCOMPARE(repo.tagsOf(a).size(), 1);
        QVERIFY(qFuzzyCompare(*repo.tagsOf(a)[0].confidence, 0.9));
        QCOMPARE(repo.tagsOf(b)[0].name, QString("Tier"));
        QVERIFY(qFuzzyCompare(*repo.tagsOf(b)[0].confidence, 0.6));
        QVERIFY(repo.suggest("Kat").isEmpty());
        QCOMPARE(repo.rename("Tier", "Haustier").size(), 2);
        QCOMPARE(repo.mediaIdsWithTag("haustier").size(), 2);
    }
    void colorSurvivesUntilTagVanishes()
    {
        const qint64 id = addMedia("/x/a.jpg");
        repo.addManual({id}, "Oma");
        repo.setColor("Oma", "#ff0000");
        QCOMPARE(repo.tagsOf(id)[0].color, QString("#ff0000"));
        repo.remove({id}, "Oma");
        repo.addManual({id}, "Oma");
        QVERIFY(repo.tagsOf(id)[0].color.isEmpty());
    }
    void cascadeOnMediaDelete()
    {
        const qint64 id = addMedia("/x/a.jpg");
        repo.addManual({id}, "Oma");
        repo.replacePeople(id, {"Anna"});
        MediaRepository().removeByPaths({"/x/a.jpg"});
        QSqlQuery q(Database::connection());
        QVERIFY(q.exec("SELECT (SELECT COUNT(*) FROM media_tags) + (SELECT COUNT(*) FROM media_people)"));
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toInt(), 0);
    }
    void peopleRoundTrip()
    {
        const qint64 id = addMedia("/x/a.jpg");
        repo.replacePeople(id, {"Oma", "Anna", "Oma"});
        QCOMPARE(repo.peopleOf(id), (QStringList{"Anna", "Oma"}));
        repo.replacePeople(id, {"Opa"});
        QCOMPARE(repo.peopleOf(id), QStringList{"Opa"});
    }
};

QTEST_GUILESS_MAIN(tst_Tags)
#include "tst_tags.moc"
