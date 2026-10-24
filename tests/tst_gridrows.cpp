#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <KLocalizedString>

#include "Database.h"
#include "GridRowsModel.h"
#include "MediaGridModel.h"
#include "MediaRangeModel.h"
#include "MediaRepository.h"

class tst_GridRows : public QObject
{
    Q_OBJECT
    QTemporaryDir work;

    // Section 0: 7 media today, section 1: 3 media 10 days ago.
    void fill()
    {
        Database::open(work.filePath(QStringLiteral("db%1.db").arg(QTest::currentTestFunction())));
        MediaRepository repo;
        const QDate today = QDate::currentDate();
        for (int i = 0; i < 10; ++i) {
            MediaRecord r;
            r.path = QStringLiteral("/lib/%1.jpg").arg(i);
            r.folder = QStringLiteral("/lib");
            r.name = QStringLiteral("%1.jpg").arg(i);
            r.smartMs = r.mtimeMs = QDateTime(i < 7 ? today : today.addDays(-10), QTime(12, 0, i)).toMSecsSinceEpoch();
            repo.upsert(r);
        }
    }

    static void loaded(MediaGridModel &m)
    {
        QSignalSpy spy(&m, &MediaGridModel::reloaded);
        m.reload();
        QVERIFY(spy.wait(5000) || spy.count() > 0);
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void layoutRowsChunkTilesByColumns()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        GridRowsModel rows;
        rows.setColumns(3);
        rows.setSource(&m);
        // H,3,3,1 / H,3
        QCOMPARE(rows.rowCount(), 6);
        QVERIFY(rows.data(rows.index(0), GridRowsModel::IsHeaderRole).toBool());
        QCOMPARE(rows.data(rows.index(3), GridRowsModel::TileCountRole).toInt(), 1);
        QCOMPARE(rows.data(rows.index(2), GridRowsModel::FirstRowRole).toInt(), 4);
        QCOMPARE(rows.layoutRowForSection(1), 4);
        QCOMPARE(rows.layoutRowForGridRow(5), 2);
        rows.setColumns(5);
        QCOMPARE(rows.rowCount(), 1 + 2 + 1 + 1); // 7 -> 5+2, 3 -> 3
    }

    void toggleRemovesAndRestoresTileRows()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        GridRowsModel rows;
        rows.setColumns(3);
        rows.setSource(&m);
        QSignalSpy removed(&rows, &QAbstractItemModel::rowsRemoved);
        m.toggleSection(0);
        QCOMPARE(removed.count(), 1);
        QCOMPARE(rows.rowCount(), 1 + 2); // H(collapsed) + H + 1 tile row
        QVERIFY(rows.data(rows.index(0), GridRowsModel::CollapsedRole).toBool());
        QCOMPARE(rows.data(rows.index(2), GridRowsModel::FirstRowRole).toInt(), 2);
        m.toggleSection(0);
        QCOMPARE(rows.rowCount(), 6);
        QCOMPARE(rows.data(rows.index(5), GridRowsModel::FirstRowRole).toInt(), 9);
    }

    void rangeModelWindowsTheSource()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        MediaRangeModel range;
        range.setSource(&m);
        range.setFirst(1);
        range.setCount(3);
        QCOMPARE(range.rowCount(), 3);
        QCOMPARE(range.data(range.index(0), MediaGridModel::MediaIdRole), m.data(m.index(1), MediaGridModel::MediaIdRole));
        QSignalSpy changed(&range, &QAbstractItemModel::dataChanged);
        m.select(2, Qt::NoModifier);
        QVERIFY(changed.count() > 0);
        QVERIFY(range.data(range.index(1), MediaGridModel::SelectedRole).toBool());
        range.setCount(100);
        QCOMPARE(range.rowCount(), m.rowCount() - 1); // clipped at the end of the source
    }
};

QTEST_GUILESS_MAIN(tst_GridRows)
#include "tst_gridrows.moc"
