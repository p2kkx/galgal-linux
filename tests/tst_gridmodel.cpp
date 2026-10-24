#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <KLocalizedString>

#include "Database.h"
#include "MediaGridModel.h"
#include "MediaRepository.h"
#include "AlbumRepository.h"
#include "TagRepository.h"

class tst_GridModel : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    static qint64 ms(const QDate &d) { return QDateTime(d, QTime(12, 0)).toMSecsSinceEpoch(); }

    // today: 2 images, 10 days ago: 1 image, 400 days ago: 1 image  -> 3 sections, 4 media, 7 rows
    void fill()
    {
        Database::open(work.filePath(QStringLiteral("db%1.db").arg(++counter)));
        MediaRepository repo;
        const QDate today = QDate::currentDate();
        const QList<QPair<QString, QDate>> items{{"a.jpg", today}, {"b.jpg", today}, {"c.jpg", today.addDays(-10)}, {"d.jpg", today.addDays(-400)}};
        for (const auto &it : items) {
            MediaRecord r;
            r.path = "/lib/" + it.first;
            r.folder = "/lib";
            r.name = it.first;
            r.smartMs = r.mtimeMs = ms(it.second);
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

    void rowCountIsMediaPlusSections()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        QCOMPARE(m.rowCount(), 7);
        QVERIFY(m.data(m.index(0), MediaGridModel::IsHeaderRole).toBool());
        QVERIFY(!m.data(m.index(1), MediaGridModel::IsHeaderRole).toBool());
        QCOMPARE(m.rowForSection(1), 3);
    }

    void toggleSectionCollapsesAndExpands()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        m.toggleSection(0);
        QCOMPARE(m.rowCount(), 5);
        QVERIFY(m.data(m.index(0), MediaGridModel::CollapsedRole).toBool());
        QCOMPARE(m.rowForSection(1), 1);
        m.toggleSection(0);
        QCOMPARE(m.rowCount(), 7);
    }

    void collapsedStateSurvivesReload()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        m.toggleSection(0);
        loaded(m);
        QCOMPARE(m.rowCount(), 5);
    }

    void unchangedReloadDoesNotResetModel()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        QSignalSpy reset(&m, &QAbstractItemModel::modelReset);
        loaded(m);
        QCOMPARE(reset.count(), 0);
    }

    void jumpMarksPerMonthWithYearFlag()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        const QVariantList marks = m.jumpMarks();
        // today, today-10d (maybe same month) and today-400d (another year): at least 2, at most 3 marks
        QVERIFY(marks.size() >= 2 && marks.size() <= 3);
        QVERIFY(marks.first().toMap().value("isYear").toBool()); // first mark of the newest year
        QVERIFY(marks.last().toMap().value("isYear").toBool()); // year change
        QCOMPARE(marks.first().toMap().value("row").toInt(), 0);
        QCOMPARE(marks.last().toMap().value("row").toInt(), m.rowForSection(2));
    }

    void selectionSkipsHeaders()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        // rows: 0 H, 1 a, 2 b, 3 H, 4 c, 5 H, 6 d
        m.select(1, Qt::NoModifier);
        m.select(6, Qt::ShiftModifier);
        QCOMPARE(m.selectedIds().size(), 4);
        QVERIFY(!m.data(m.index(3), MediaGridModel::SelectedRole).toBool());
        m.select(2, Qt::ControlModifier);
        QCOMPARE(m.selectedIds().size(), 3);
        m.select(0, Qt::NoModifier); // header: ignored
        QCOMPARE(m.selectedIds().size(), 3);
        m.clearSelection();
        QCOMPARE(m.selectedIds().size(), 0);
    }

    void modelReloadsOnFilterChange()
    {
        fill();
        TagRepository().addManual({MediaRepository().list(SortMode::Name, false)[0].id}, "Oma"); // a.jpg
        MediaGridModel m;
        loaded(m);
        QCOMPARE(m.mediaCount(), 4);
        QSignalSpy spy(&m, &MediaGridModel::reloaded);
        m.setTag("oma");
        QVERIFY(spy.wait(5000));
        QCOMPARE(m.mediaCount(), 1);
        m.setTag("");
        m.setFolder("/nirgends");
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 0, 5000);
        m.setFolder("/lib");
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 4, 5000);
    }

    void excludedFoldersHideAndRevealMediaExpandsSection()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        const qint64 oldest = m.mediaIdAt(m.rowCount() - 1); // d.jpg, 400 days ago, last section
        const int lastSection = m.sectionTotal() - 1;
        m.toggleSection(lastSection);
        QCOMPARE(m.rowForMedia(oldest), -1);
        m.revealMedia(oldest);
        QVERIFY(m.rowForMedia(oldest) >= 0);
        m.revealMedia(oldest); // already open: stays open
        QVERIFY(m.rowForMedia(oldest) >= 0);
        m.revealMedia(424242); // unknown id: harmless
        m.setExcludedFolders({"/lib"});
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 0, 5000);
        m.setExcludedFolders({"/lib/other"});
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 4, 5000);
    }

    void mediaTypePropertyFiltersAndReloads()
    {
        fill();
        const auto all = MediaRepository().list(SortMode::Name, false);
        MediaRecord v = all[0];
        v.path = "/lib/clip.mp4";
        v.name = "clip.mp4";
        v.type = MediaType::Video;
        MediaRepository().upsert(v);
        MediaGridModel m;
        loaded(m);
        QCOMPARE(m.mediaCount(), 5);
        QSignalSpy spy(&m, &MediaGridModel::reloaded);
        m.setMediaType(1);
        QVERIFY(spy.wait(5000));
        QCOMPARE(m.mediaCount(), 1);
        m.setMediaType(-1);
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 5, 5000);
    }

    void albumFilterShowsOnlyMembers()
    {
        fill();
        const auto all = MediaRepository().list(SortMode::Name, false);
        AlbumRepository albums("pc");
        const qint64 album = albums.create("A");
        albums.addMedia(album, {all[0].id, all[2].id});
        MediaGridModel m;
        loaded(m);
        QCOMPARE(m.mediaCount(), 4);
        QSignalSpy spy(&m, &MediaGridModel::reloaded);
        m.setAlbumId(album);
        QVERIFY(spy.wait(5000));
        QCOMPARE(m.mediaCount(), 2);
        // an entry whose picture is gone is simply not a tile (the album page counts it separately)
        MediaRepository().removeByPaths({all[0].path});
        m.reload();
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 1, 5000);
        m.setAlbumId(0);
        QTRY_COMPARE_WITH_TIMEOUT(m.mediaCount(), 3, 5000);
    }

    void sourceRoleTellsLocalFromCloud()
    {
        fill();
        const auto all = MediaRepository().list(SortMode::Name, false);
        MediaRepository().updateCloud(all[0].id, 2, "/x/a.jpg", "e", 0);
        MediaRepository().updateCloud(all[1].id, 1, "/x/b.jpg", "e", 0);
        MediaGridModel m;
        loaded(m);
        QMap<qint64, int> sources;
        for (int row = 0; row < m.rowCount(); ++row) {
            if (!m.data(m.index(row), MediaGridModel::IsHeaderRole).toBool()) {
                sources[m.data(m.index(row), MediaGridModel::MediaIdRole).toLongLong()] = m.data(m.index(row), MediaGridModel::SourceRole).toInt();
            }
        }
        QCOMPARE(sources[all[0].id], 2);
        QCOMPARE(sources[all[1].id], 1);
        QCOMPARE(sources[all[2].id], 0);
    }

    void replacedFileRefreshesTheTileStamp()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        const qint64 id = m.mediaIdAt(1);
        const qint64 before = m.data(m.index(1), MediaGridModel::StampRole).toLongLong();
        MediaRecord r = *MediaRepository().get(id);
        r.size += 1234; // "replace original": same mtime, different content
        MediaRepository().upsert(r);
        loaded(m);
        QVERIFY(m.data(m.index(1), MediaGridModel::StampRole).toLongLong() != before);
    }

    void favoritesOnlyAndSortChange()
    {
        fill();
        MediaGridModel m;
        loaded(m);
        MediaRepository().setFavorite(m.data(m.index(4), MediaGridModel::MediaIdRole).toLongLong(), true);
        m.setFavoritesOnly(true);
        QSignalSpy spy(&m, &MediaGridModel::reloaded);
        QVERIFY(spy.wait(5000));
        QCOMPARE(m.rowCount(), 2); // one header + one favorite
        m.setFavoritesOnly(false);
        QVERIFY(spy.wait(5000));
        m.setSortMode(static_cast<int>(SortMode::Name));
        QVERIFY(spy.wait(5000));
        QCOMPARE(m.rowCount(), 4 + 4); // initials a, b, c, d
    }
};

QTEST_GUILESS_MAIN(tst_GridModel)
#include "tst_gridmodel.moc"
