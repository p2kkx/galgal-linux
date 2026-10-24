#include <QTest>

#include "CollectionMerge.h"

namespace {

CollectionItem item(const QString &path, const QString &added, const QString &name = {}, qint64 size = 1)
{
    CollectionItem i;
    i.path = path;
    i.name = name.isEmpty() ? path.mid(path.lastIndexOf('/') + 1) : name;
    i.size = size;
    i.addedAt = added;
    return i;
}

CollectionItem localOnly(const QString &device, const QString &name, qint64 size, const QString &added)
{
    CollectionItem i;
    i.name = name;
    i.size = size;
    i.localOnlyDevice = device;
    i.addedAt = added;
    return i;
}

CollectionRemoved removed(const QString &path, const QString &at)
{
    CollectionRemoved r;
    r.path = path;
    r.removedAt = at;
    return r;
}

Collection album(const QString &modified, const QList<CollectionItem> &items = {}, const QList<CollectionRemoved> &gone = {}, const QString &name = "Urlaub")
{
    Collection c;
    c.id = "id-1";
    c.name = name;
    c.createdAt = "2026-01-01T00:00:00Z";
    c.modifiedAt = modified;
    c.modifiedBy = "dev";
    c.items = items;
    c.removed = gone;
    return c;
}

Collection grave(const QString &at)
{
    Collection c;
    c.id = "id-1";
    c.deleted = true;
    c.deletedAt = at;
    return c;
}

MergeContext ctx(const QString &now = "2026-10-24T12:00:00Z", bool changed = false, const QString &lastSync = "2026-10-01T00:00:00Z")
{
    MergeContext c;
    c.now = QDateTime::fromString(now, Qt::ISODate);
    c.device = "pc";
    c.localChangedSinceLastSync = changed;
    c.lastSyncAt = QDateTime::fromString(lastSync, Qt::ISODate);
    return c;
}

QStringList keys(const Collection &c)
{
    QStringList out;
    for (const auto &i : c.items) {
        out << i.key();
    }
    return out;
}

QStringList removedKeys(const Collection &c)
{
    QStringList out;
    for (const auto &r : c.removed) {
        out << r.key();
    }
    return out;
}

}

class tst_CollectionMerge : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void unionByKey()
    {
        const Collection a = album("2026-10-02T00:00:00Z", {item("../x/1.jpg", "2026-10-02T00:00:00Z"), item("../x/2.jpg", "2026-10-02T00:00:01Z")});
        const Collection b = album("2026-10-03T00:00:00Z", {item("../x/2.jpg", "2026-10-03T00:00:00Z"), item("../x/3.jpg", "2026-10-03T00:00:01Z")});
        const Collection m = CollectionMerge::merge(a, b, ctx());
        QCOMPARE(keys(m), (QStringList{"../x/1.jpg", "../x/2.jpg", "../x/3.jpg"}));
        QCOMPARE(m.id, QString("id-1"));
        QCOMPARE(m.modifiedAt, QString("2026-10-03T00:00:00Z"));
    }
    void removedBeatsOlderAdd()
    {
        const Collection local = album("2026-10-05T00:00:00Z", {}, {removed("../x/1.jpg", "2026-10-05T00:00:00Z")});
        const Collection remote = album("2026-10-02T00:00:00Z", {item("../x/1.jpg", "2026-10-02T00:00:00Z"), item("../x/2.jpg", "2026-10-02T00:00:00Z")});
        const Collection m = CollectionMerge::merge(local, remote, ctx());
        QCOMPARE(keys(m), QStringList{"../x/2.jpg"});
        QCOMPARE(removedKeys(m), QStringList{"../x/1.jpg"}); // the tombstone travels on
    }
    void addAfterRemoveWins()
    {
        const Collection local = album("2026-10-08T00:00:00Z", {item("../x/1.jpg", "2026-10-08T00:00:00Z")});
        const Collection remote = album("2026-10-05T00:00:00Z", {}, {removed("../x/1.jpg", "2026-10-05T00:00:00Z")});
        const Collection m = CollectionMerge::merge(local, remote, ctx());
        QCOMPARE(keys(m), QStringList{"../x/1.jpg"});
        QVERIFY(m.removed.isEmpty()); // the tombstone is obsolete
    }
    void tombstonesOlderThan90DaysDropped()
    {
        const Collection a = album("2026-10-20T00:00:00Z", {}, {removed("../x/old.jpg", "2026-06-01T00:00:00Z"), removed("../x/recent.jpg", "2026-10-01T00:00:00Z")});
        const Collection m = CollectionMerge::merge(a, album("2026-10-01T00:00:00Z"), ctx("2026-10-24T00:00:00Z"));
        QCOMPARE(removedKeys(m), QStringList{"../x/recent.jpg"});
        // exactly at the border: 90 days kept, 91 dropped
        const Collection b = album("2026-10-20T00:00:00Z", {}, {removed("a", "2026-07-26T00:00:00Z"), removed("b", "2026-07-25T00:00:00Z")});
        const Collection m2 = CollectionMerge::merge(b, album("2026-10-01T00:00:00Z"), ctx("2026-10-24T00:00:00Z"));
        QCOMPARE(removedKeys(m2), QStringList{"a"});
    }
    void deleteWinsWithoutLocalChanges()
    {
        const Collection local = album("2026-10-02T00:00:00Z", {item("../x/1.jpg", "2026-10-02T00:00:00Z")});
        const Collection m = CollectionMerge::merge(local, grave("2026-10-10T00:00:00Z"), ctx("2026-10-24T00:00:00Z", false));
        QVERIFY(m.deleted);
        QCOMPARE(m.deletedAt, QString("2026-10-10T00:00:00Z"));
        // and the mirror image: we deleted, the other side did not touch it since
        const Collection remote = album("2026-10-02T00:00:00Z", {item("../x/1.jpg", "2026-10-02T00:00:00Z")});
        QVERIFY(CollectionMerge::merge(grave("2026-10-10T00:00:00Z"), remote, ctx()).deleted);
    }
    void localChangesAfterDeleteKeepAlbumAlive()
    {
        // offline device edited after the grave was written
        const Collection local = album("2026-10-12T00:00:00Z", {item("../x/1.jpg", "2026-10-02T00:00:00Z"), item("../x/new.jpg", "2026-10-12T00:00:00Z")});
        const Collection m = CollectionMerge::merge(local, grave("2026-10-10T00:00:00Z"), ctx("2026-10-24T00:00:00Z", true));
        QVERIFY(!m.deleted);
        QCOMPARE(keys(m), (QStringList{"../x/1.jpg", "../x/new.jpg"}));
        // changed, but before the deletion: the deletion wins
        const Collection earlier = album("2026-10-09T00:00:00Z", {item("../x/1.jpg", "2026-10-09T00:00:00Z")});
        QVERIFY(CollectionMerge::merge(earlier, grave("2026-10-10T00:00:00Z"), ctx("2026-10-24T00:00:00Z", true)).deleted);
        // we deleted, but the other device changed the album afterwards: it lives on with their content
        const Collection remote = album("2026-10-12T00:00:00Z", {item("../x/r.jpg", "2026-10-12T00:00:00Z")});
        const Collection revived = CollectionMerge::merge(grave("2026-10-10T00:00:00Z"), remote, ctx());
        QVERIFY(!revived.deleted);
        QCOMPARE(keys(revived), QStringList{"../x/r.jpg"});
    }
    void sameIdNewestModifiedWins()
    {
        const QList<Collection> files{album("2026-10-02T00:00:00Z"), album("2026-10-09T00:00:00Z"), album("2026-10-05T00:00:00Z")};
        QCOMPARE(CollectionMerge::newestIndex(files), 1);
        QCOMPARE(CollectionMerge::newestIndex({album("2026-10-02T00:00:00Z"), album("2026-10-02T00:00:00Z")}), 0); // tie: the first
        QCOMPARE(CollectionMerge::newestIndex({}), -1);
    }
    void localOnlyKeyedByDevice()
    {
        const Collection a = album("2026-10-02T00:00:00Z", {localOnly("pc", "same.jpg", 5, "2026-10-02T00:00:00Z")});
        const Collection b = album("2026-10-03T00:00:00Z", {localOnly("phone", "same.jpg", 5, "2026-10-03T00:00:00Z")});
        const Collection m = CollectionMerge::merge(a, b, ctx());
        QCOMPARE(m.items.size(), 2); // same name and size on two devices are two entries
        QCOMPARE(keys(m), (QStringList{"local:pc:same.jpg|5", "local:phone:same.jpg|5"}));
        // a local-only entry removed with name/size/device
        CollectionRemoved r;
        r.name = "same.jpg";
        r.size = 5;
        r.device = "pc";
        r.removedAt = "2026-10-04T00:00:00Z";
        const Collection withTomb = album("2026-10-04T00:00:00Z", {}, {r});
        const Collection m2 = CollectionMerge::merge(withTomb, m, ctx());
        QCOMPARE(keys(m2), QStringList{"local:phone:same.jpg|5"});
    }
    void nameFromTheNewerSide()
    {
        const Collection a = album("2026-10-02T00:00:00Z", {}, {}, "Old name");
        const Collection b = album("2026-10-05T00:00:00Z", {}, {}, "New name");
        QCOMPARE(CollectionMerge::merge(a, b, ctx()).name, QString("New name"));
        QCOMPARE(CollectionMerge::merge(b, a, ctx()).name, QString("New name"));
    }
    void mergeIsCommutativeForItemsAndIdempotent()
    {
        const Collection a = album("2026-10-05T00:00:00Z", {item("../1.jpg", "2026-10-08T00:00:00Z"), item("../2.jpg", "2026-10-06T00:00:00Z")},
                                   {removed("../3.jpg", "2026-10-04T00:00:00Z")});
        const Collection b = album("2026-10-07T00:00:00Z", {item("../3.jpg", "2026-10-03T00:00:00Z"), item("../2.jpg", "2026-10-02T00:00:00Z"), item("../4.jpg", "2026-10-07T00:00:00Z")},
                                   {removed("../1.jpg", "2026-10-02T00:00:00Z")});
        const Collection ab = CollectionMerge::merge(a, b, ctx());
        const Collection ba = CollectionMerge::merge(b, a, ctx());
        QCOMPARE(keys(ab), keys(ba));
        QCOMPARE(removedKeys(ab), removedKeys(ba));
        // 3 was removed after it was added; 1 was removed (10-02) but added again later (10-08); order = time of adding
        QCOMPARE(keys(ab), (QStringList{"../2.jpg", "../4.jpg", "../1.jpg"}));
        QCOMPARE(removedKeys(ab), QStringList{"../3.jpg"});
        const Collection again = CollectionMerge::merge(ab, ab, ctx());
        QCOMPARE(keys(again), keys(ab));
        QCOMPARE(removedKeys(again), removedKeys(ab));
        QCOMPARE(CollectionMerge::merge(ab, a, ctx()).items.size(), ab.items.size()); // merging an older state changes nothing
    }
};

QTEST_GUILESS_MAIN(tst_CollectionMerge)
#include "tst_collectionmerge.moc"
