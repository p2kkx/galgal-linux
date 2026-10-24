#include <KLocalizedString>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "CollectionFile.h"

namespace {

struct FakeIndex : MediaIndexView {
    QList<MediaCandidate> rows;
    QList<MediaCandidate> byRemotePath(const QString &remote) const override
    {
        QList<MediaCandidate> out;
        for (const auto &r : rows) {
            if (r.remotePath == remote) {
                out << r;
            }
        }
        return out;
    }
    QList<MediaCandidate> byNameSize(const QString &name, qint64 size) const override
    {
        QList<MediaCandidate> out;
        for (const auto &r : rows) {
            if (r.name == name && r.size == size) {
                out << r;
            }
        }
        return out;
    }
};

MediaCandidate row(qint64 id, const QString &name, qint64 size, const QString &remote = {}, int source = 0, const QString &taken = {})
{
    MediaCandidate c;
    c.id = id;
    c.name = name;
    c.size = size;
    c.remotePath = remote;
    c.source = source;
    c.takenAt = taken;
    return c;
}

CollectionItem item(const QString &path, const QString &name, qint64 size, const QString &taken = {})
{
    CollectionItem i;
    i.path = path;
    i.name = name;
    i.size = size;
    i.takenAt = taken;
    i.addedAt = "2026-10-24T12:01:00Z";
    return i;
}

}

class tst_CollectionFile : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void roundTripKeepsEverything()
    {
        Collection c;
        c.id = "6f1c2b7e-1111-2222-3333-444455556666";
        c.name = "Urlaub 2026 🏖️ Ärger";
        c.createdAt = "2026-10-24T12:00:00Z";
        c.modifiedAt = "2026-10-24T12:30:00Z";
        c.modifiedBy = "galgal-linux@pc";
        c.items << item("../Fotos/2026/IMG_0001.jpg", "IMG_0001.jpg", 3481234, "2026-07-01T10:22:13");
        CollectionItem local = item({}, "only here.jpg", 99);
        local.localOnlyDevice = "galgal-linux@pc";
        c.items << local;
        CollectionRemoved gone;
        gone.path = "../Fotos/2026/IMG_0002.jpg";
        gone.removedAt = "2026-10-24T12:05:00Z";
        CollectionRemoved goneLocal;
        goneLocal.name = "old local.jpg";
        goneLocal.size = 5;
        goneLocal.device = "phone";
        goneLocal.removedAt = "2026-10-24T12:06:00Z";
        c.removed << gone << goneLocal;

        const QByteArray json = CollectionFile::toJson(c);
        const QJsonObject o = QJsonDocument::fromJson(json).object();
        QCOMPARE(o["format"].toString(), QString("galgal-collection"));
        QCOMPARE(o["version"].toInt(), 1);
        QVERIFY(o["items"].toArray()[1].toObject()["path"].isNull()); // local-only: path is null …
        QCOMPARE(o["items"].toArray()[1].toObject()["localOnly"].toObject()["device"].toString(), QString("galgal-linux@pc"));
        QVERIFY(o["items"].toArray()[0].toObject()["localOnly"].isNull()); // … and the other way round
        QVERIFY(!json.contains("/home")); // no local path anywhere

        QString error;
        const auto back = CollectionFile::fromJson(json, &error);
        QVERIFY2(back.has_value(), qPrintable(error));
        QCOMPARE(back->id, c.id);
        QCOMPARE(back->name, c.name);
        QCOMPARE(back->modifiedBy, c.modifiedBy);
        QCOMPARE(back->items.size(), 2);
        QCOMPARE(back->items[0].path, c.items[0].path);
        QCOMPARE(back->items[0].size, qint64(3481234));
        QCOMPARE(back->items[0].takenAt, QString("2026-07-01T10:22:13"));
        QCOMPARE(back->items[1].localOnlyDevice, QString("galgal-linux@pc"));
        QVERIFY(back->items[1].path.isEmpty());
        QCOMPARE(back->removed.size(), 2);
        QCOMPARE(back->removed[0].path, gone.path);
        QCOMPARE(back->removed[1].device, QString("phone"));
        QCOMPARE(back->removed[1].key(), QString("local:phone:old local.jpg|5"));
        QCOMPARE(back->items[1].key(), QString("local:galgal-linux@pc:only here.jpg|99"));
        QCOMPARE(back->items[0].key(), QString("../Fotos/2026/IMG_0001.jpg"));
        QVERIFY(!back->deleted);
    }
    void graveRoundTrips()
    {
        Collection grave;
        grave.id = "abc";
        grave.deleted = true;
        grave.deletedAt = "2026-10-25T08:00:00Z";
        const auto back = CollectionFile::fromJson(CollectionFile::toJson(grave), nullptr);
        QVERIFY(back.has_value());
        QVERIFY(back->deleted);
        QCOMPARE(back->deletedAt, QString("2026-10-25T08:00:00Z"));
        QCOMPARE(back->id, QString("abc"));
    }
    void futureVersionIsRejectedUnknownFieldsTolerated()
    {
        QString error;
        QVERIFY(!CollectionFile::fromJson(R"({"format":"galgal-collection","version":2,"id":"x","name":"n","items":[]})", &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!CollectionFile::fromJson(R"({"format":"something-else","version":1,"id":"x"})", &error));
        QVERIFY(!CollectionFile::fromJson("not json at all", &error));
        QVERIFY(!CollectionFile::fromJson(R"({"format":"galgal-collection","version":1,"name":"n"})", &error)); // no id
        const auto ok = CollectionFile::fromJson(
            R"({"format":"galgal-collection","version":1,"id":"x","name":"n","extra":{"a":1},
                "items":[{"path":"a.jpg","name":"a.jpg","size":1,"addedAt":"2026-01-01T00:00:00Z","future":true}],"removed":[]})",
            &error);
        QVERIFY2(ok.has_value(), qPrintable(error));
        QCOMPARE(ok->items.size(), 1);
    }
    void fileNameSanitising()
    {
        QCOMPARE(CollectionFile::fileName("Urlaub 2026"), QString("Urlaub 2026.galgal.json"));
        QCOMPARE(CollectionFile::fileName("a/b:c*d?e\"f<g>h|i\\j"), QString("a_b_c_d_e_f_g_h_i_j.galgal.json"));
        QCOMPARE(CollectionFile::fileName("  spaced  "), QString("spaced.galgal.json"));
        QCOMPARE(CollectionFile::fileName(".."), QString("Album.galgal.json"));
        QCOMPARE(CollectionFile::fileName(""), QString("Album.galgal.json"));
        QCOMPARE(CollectionFile::fileName("tab\there\nnewline"), QString("tab_here_newline.galgal.json"));
        QCOMPARE(CollectionFile::fileName("Ärger 🏖️"), QString("Ärger 🏖️.galgal.json"));
        const QString longName = CollectionFile::fileName(QString(300, 'x'));
        QCOMPARE(longName, QString(120, 'x') + ".galgal.json");
        const QString emoji = CollectionFile::fileName(QString("😀").repeated(200)); // never cut inside a surrogate pair
        const QString base = emoji.left(emoji.size() - 12);
        QCOMPARE(base.toUcs4().size(), 120);
    }
    void relativeAndResolveAreInverse()
    {
        struct Case {
            QString dir, file, rel;
        };
        const QList<Case> cases{
            {"/galgal-collections", "/Fotos/2026/IMG_0001.jpg", "../Fotos/2026/IMG_0001.jpg"},
            {"/Fotos/galgal-collections", "/Fotos/2026/a b.jpg", "../2026/a b.jpg"}, // inside the pictures folder
            {"/Fotos", "/Fotos/x.jpg", "x.jpg"},
            {"/a/b/c", "/x.jpg", "../../../x.jpg"},
            {"/Urlaub/Ärger & 100%", "/Urlaub/Ärger & 100%/#1.jpg", "#1.jpg"},
            {"/", "/top.jpg", "top.jpg"},
        };
        for (const Case &c : cases) {
            QCOMPARE(CollectionFile::relativePath(c.dir, c.file), c.rel);
            QCOMPARE(CollectionFile::resolvePath(c.dir, c.rel), c.file);
        }
        QCOMPARE(CollectionFile::resolvePath("/a", "../../../x.jpg"), QString("/x.jpg")); // cannot climb above the root
        QCOMPARE(CollectionFile::resolvePath("/a", "./b/../c.jpg"), QString("/a/c.jpg"));
        QCOMPARE(CollectionFile::resolvePath("/a", "/abs/x.jpg"), QString("/abs/x.jpg"));
    }
    void movedPicturesFolderKeepsRelativePathsValid()
    {
        // collections folder inside the pictures folder: moving the whole pictures folder changes nothing in the file
        const QString rel = CollectionFile::relativePath("/Fotos/galgal-collections", "/Fotos/2026/a.jpg");
        QCOMPARE(CollectionFile::resolvePath("/Archiv/Fotos/galgal-collections", rel), QString("/Archiv/Fotos/2026/a.jpg"));
    }
    void matchOrder()
    {
        FakeIndex idx;
        idx.rows << row(1, "a.jpg", 100, "/Fotos/a.jpg", 1);        // cloud-only
        idx.rows << row(2, "b.jpg", 200, "/Fotos/b.jpg", 2);        // synced to this computer (local + cloud)
        idx.rows << row(3, "a.jpg", 100, {}, 0);                    // an unrelated local file with the same name and size
        const CollectionItem byPath = item("../Fotos/a.jpg", "a.jpg", 100);
        const auto m1 = CollectionFile::match(byPath, "/galgal-collections", idx, "pc");
        QCOMPARE(m1.kind, CollectionFile::MatchKind::ByPath);
        QCOMPARE(m1.mediaId, qint64(1)); // the path wins over the name+size twin
        const auto m2 = CollectionFile::match(item("../Fotos/b.jpg", "b.jpg", 200), "/galgal-collections", idx, "pc");
        QCOMPARE(m2.kind, CollectionFile::MatchKind::ByLink);
        QCOMPARE(m2.mediaId, qint64(2));
        // path no longer valid: name + size finds the local file
        const auto m3 = CollectionFile::match(item("../Weg/c.jpg", "a.jpg", 100), "/galgal-collections", idx, "pc");
        QCOMPARE(m3.kind, CollectionFile::MatchKind::Ambiguous); // the cloud row and the local row both fit
        QCOMPARE(m3.mediaId, qint64(0));
        const auto none = CollectionFile::match(item("../Weg/z.jpg", "z.jpg", 5), "/galgal-collections", idx, "pc");
        QCOMPARE(none.kind, CollectionFile::MatchKind::None);
    }
    void ambiguousNameAndSizeIsNotMatched()
    {
        FakeIndex idx;
        idx.rows << row(1, "IMG_1.jpg", 500, {}, 0, "2026-07-01T10:00:00");
        idx.rows << row(2, "IMG_1.jpg", 500, {}, 0, "2026-07-02T10:00:00");
        // the date narrows it down
        const auto dated = CollectionFile::match(item("../x/IMG_1.jpg", "IMG_1.jpg", 500, "2026-07-02T10:00:00"), "/c", idx, "pc");
        QCOMPARE(dated.kind, CollectionFile::MatchKind::ByNameSizeDate);
        QCOMPARE(dated.mediaId, qint64(2));
        // without a date it cannot be decided
        const auto undated = CollectionFile::match(item("../x/IMG_1.jpg", "IMG_1.jpg", 500), "/c", idx, "pc");
        QCOMPARE(undated.kind, CollectionFile::MatchKind::Ambiguous);
        QCOMPARE(undated.mediaId, qint64(0));
        // two rows with the same date: still ambiguous
        idx.rows << row(3, "IMG_1.jpg", 500, {}, 0, "2026-07-02T10:00:00");
        QCOMPARE(CollectionFile::match(item("../x/IMG_1.jpg", "IMG_1.jpg", 500, "2026-07-02T10:00:00"), "/c", idx, "pc").kind, CollectionFile::MatchKind::Ambiguous);
    }
    void localOnlyItemsMatchOnlyOnTheirOwnDevice()
    {
        FakeIndex idx;
        idx.rows << row(7, "mine.jpg", 42, {}, 0);
        CollectionItem it = item({}, "mine.jpg", 42);
        it.localOnlyDevice = "pc";
        QCOMPARE(CollectionFile::match(it, "/c", idx, "pc").mediaId, qint64(7));
        QCOMPARE(CollectionFile::match(it, "/c", idx, "phone").kind, CollectionFile::MatchKind::None); // other device: not available here
    }
    void selfHealingOnlyWhenUnique()
    {
        FakeIndex idx;
        idx.rows << row(1, "a.jpg", 100, "/Neu/Ort/a.jpg", 1);
        const CollectionItem old = item("../Alt/a.jpg", "a.jpg", 100);
        const auto m = CollectionFile::match(old, "/galgal-collections", idx, "pc");
        QCOMPARE(m.kind, CollectionFile::MatchKind::ByNameSize);
        QCOMPARE(CollectionFile::healedPath(old, m, "/galgal-collections", idx), QString("../Neu/Ort/a.jpg"));
        // already correct: nothing to heal
        const CollectionItem good = item("../Neu/Ort/a.jpg", "a.jpg", 100);
        QVERIFY(CollectionFile::healedPath(good, CollectionFile::match(good, "/galgal-collections", idx, "pc"), "/galgal-collections", idx).isEmpty());
        // ambiguous: never touched
        idx.rows << row(2, "a.jpg", 100, "/Zweit/a.jpg", 1);
        const auto amb = CollectionFile::match(old, "/galgal-collections", idx, "pc");
        QCOMPARE(amb.kind, CollectionFile::MatchKind::Ambiguous);
        QVERIFY(CollectionFile::healedPath(old, amb, "/galgal-collections", idx).isEmpty());
    }
};

QTEST_GUILESS_MAIN(tst_CollectionFile)
#include "tst_collectionfile.moc"
