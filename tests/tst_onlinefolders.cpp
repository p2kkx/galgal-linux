#include <QTimeZone>
#include <KLocalizedString>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include "Database.h"
#include "FakeNextcloud.h"
#include "MediaRepository.h"
#include "OnlineFolderRepository.h"
#include "TagRepository.h"
#include "WebDavClient.h"

class tst_OnlineFolders : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;
    OnlineFolderRepository repo;
    static constexpr qint64 kT0 = 1'000'000'000;
    static constexpr qint64 kMin = 60 * 1000;

    static WebDavClient client(const FakeNextcloud &nc, const QString &password = "secret")
    {
        return WebDavClient(NextcloudAccount{nc.url(), "alice"}, password, 3000);
    }
    static QList<MediaRecord> cloudRows()
    {
        QList<MediaRecord> out;
        for (const MediaRecord &r : MediaRepository().list(SortMode::Name, false)) {
            if (r.source != 0) {
                out << r;
            }
        }
        return out;
    }
    static QStringList remotePaths()
    {
        QStringList out;
        for (const MediaRecord &r : cloudRows()) {
            out << r.remotePath;
        }
        out.sort();
        return out;
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("o%1.db").arg(++counter)))); }

    void firstListingCreatesCloudRows()
    {
        FakeNextcloud nc;
        const QDateTime m = QDateTime::fromSecsSinceEpoch(1700000000, QTimeZone::utc());
        nc.putFile("/Fotos/a.jpg", QByteArray(10, 'x'), m);
        nc.putFile("/Fotos/clip.mp4", QByteArray(20, 'y'), m);
        auto dav = client(nc);
        repo.setSelected({"/Fotos"});
        const auto r = repo.refresh(dav, "/Fotos", false, kT0);
        QVERIFY(!r.failed);
        QCOMPARE(r.added, 2);
        const auto rows = cloudRows();
        QCOMPARE(rows.size(), 2);
        const MediaRecord a = rows[0].name == "a.jpg" ? rows[0] : rows[1];
        QCOMPARE(a.path, QString("nextcloud:/Fotos/a.jpg"));
        QCOMPARE(a.folder, QString("nextcloud:/Fotos"));
        QCOMPARE(a.source, 1);
        QCOMPARE(a.remotePath, QString("/Fotos/a.jpg"));
        QCOMPARE(a.remoteEtag, nc.etagOf("/Fotos/a.jpg"));
        QCOMPARE(a.size, 10);
        QCOMPARE(a.mtimeMs, m.toMSecsSinceEpoch());
        QCOMPARE(a.type, MediaType::Photo);
        const MediaRecord v = rows[0].name == "clip.mp4" ? rows[0] : rows[1];
        QCOMPARE(v.type, MediaType::Video);
    }
    void etagChangeUpdatesRow()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/a.jpg", QByteArray(10, 'x'));
        auto dav = client(nc);
        repo.setSelected({"/Fotos"});
        repo.refresh(dav, "/Fotos", false, kT0);
        const qint64 id = cloudRows()[0].id;
        nc.putFile("/Fotos/a.jpg", QByteArray(30, 'z'), QDateTime::fromSecsSinceEpoch(1800000000, QTimeZone::utc()));
        const auto r = repo.refresh(dav, "/Fotos", true, kT0 + 1);
        QCOMPARE(r.updated, 1);
        QCOMPARE(r.added, 0);
        const MediaRecord row = *MediaRepository().get(id);
        QCOMPARE(row.size, 30);
        QCOMPARE(row.remoteEtag, nc.etagOf("/Fotos/a.jpg"));
        QCOMPARE(row.mtimeMs, qint64(1800000000) * 1000);
        QCOMPARE(repo.refresh(dav, "/Fotos", true, kT0 + 2).updated, 0); // unchanged
    }
    void missingTwiceDeletes()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/a.jpg", "x");
        nc.putFile("/Fotos/b.jpg", "y");
        auto dav = client(nc);
        repo.setSelected({"/Fotos"});
        repo.refresh(dav, "/Fotos", false, kT0);
        const qint64 idA = MediaRepository().byFolderPrefix("nextcloud:/Fotos").value("nextcloud:/Fotos/a.jpg").id;
        TagRepository().addManual({idA}, "Oma");
        QVERIFY(dav.remove("/Fotos/a.jpg").ok());
        QCOMPARE(repo.refresh(dav, "/Fotos", true, kT0 + 1).removed, 0); // first miss: kept
        QCOMPARE(MediaRepository().get(idA)->missingListings, 1);
        // it comes back: counter resets
        nc.putFile("/Fotos/a.jpg", "x");
        repo.refresh(dav, "/Fotos", true, kT0 + 2);
        QCOMPARE(MediaRepository().get(idA)->missingListings, 0);
        QVERIFY(dav.remove("/Fotos/a.jpg").ok());
        repo.refresh(dav, "/Fotos", true, kT0 + 3);
        QCOMPARE(repo.refresh(dav, "/Fotos", true, kT0 + 4).removed, 1); // second miss in a row: gone, tags with it
        QVERIFY(!MediaRepository().get(idA).has_value());
        QCOMPARE(remotePaths(), QStringList{"/Fotos/b.jpg"});
    }
    void failedListingKeepsRowsAndDoesNotCountAsMissing()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/a.jpg", "x");
        nc.putFile("/Fotos/sub/b.jpg", "y");
        auto dav = client(nc);
        repo.setSelected({"/Fotos"});
        repo.refresh(dav, "/Fotos", false, kT0);
        QCOMPARE(cloudRows().size(), 2);
        for (int mode = 0; mode < 3; ++mode) {
            nc.setOffline(mode == 0);
            nc.setStatusOverride(mode == 1 ? 500 : mode == 2 ? 401 : 0);
            const auto r = repo.refresh(dav, "/Fotos", true, kT0 + 10 + mode);
            QVERIFY(r.failed);
            QVERIFY(!r.error.isEmpty());
            QCOMPARE(cloudRows().size(), 2);
            for (const MediaRecord &row : cloudRows()) {
                QCOMPARE(row.missingListings, 0);
            }
        }
        nc.setOffline(false);
        nc.setStatusOverride(0);
        // a half-failed listing (sub folder unreachable) must not delete anything either
        nc.putFile("/Fotos/extra.jpg", "z");
        QVERIFY(!repo.refresh(dav, "/Fotos", true, kT0 + 20).failed);
        QCOMPARE(cloudRows().size(), 3);
    }
    void throttleTenMinutes()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/a.jpg", "x");
        auto dav = client(nc);
        repo.setSelected({"/Fotos"});
        QVERIFY(!repo.refresh(dav, "/Fotos", false, kT0).throttled);
        nc.clearRequests();
        QVERIFY(repo.refresh(dav, "/Fotos", false, kT0 + 9 * kMin).throttled);
        QCOMPARE(nc.requestCount(), 0);
        QVERIFY(!repo.refresh(dav, "/Fotos", true, kT0 + 9 * kMin).throttled); // force
        QVERIFY(nc.requestCount() > 0);
        nc.clearRequests();
        QVERIFY(!repo.refresh(dav, "/Fotos", false, kT0 + 9 * kMin + 11 * kMin).throttled);
        QVERIFY(nc.requestCount() > 0);
    }
    void deselectedFolderRowsAreRemovedOnlyWhenServerReachable()
    {
        FakeNextcloud nc;
        nc.putFile("/A/a.jpg", "x");
        nc.putFile("/B/b.jpg", "y");
        auto dav = client(nc);
        repo.setSelected({"/A", "/B"});
        repo.refreshAll(dav, true, kT0);
        QCOMPARE(remotePaths(), (QStringList{"/A/a.jpg", "/B/b.jpg"}));
        repo.setSelected({"/A"});
        QCOMPARE(repo.selected(), QStringList{"/A"});
        nc.setOffline(true);
        QVERIFY(repo.refreshAll(dav, true, kT0 + 1).failed);
        QCOMPARE(remotePaths(), (QStringList{"/A/a.jpg", "/B/b.jpg"})); // nothing happens while the server is away
        nc.setOffline(false);
        const auto r = repo.refreshAll(dav, true, kT0 + 2);
        QVERIFY(!r.failed);
        QCOMPARE(r.removed, 1);
        QCOMPARE(remotePaths(), QStringList{"/A/a.jpg"});
        // nothing selected at all: everything goes, but only after a reachability check
        repo.setSelected({});
        nc.setStatusOverride(503);
        repo.refreshAll(dav, true, kT0 + 3);
        QCOMPARE(remotePaths().size(), 1);
        nc.setStatusOverride(0);
        repo.refreshAll(dav, true, kT0 + 4);
        QVERIFY(remotePaths().isEmpty());
    }
    void subfoldersAndOddNames()
    {
        FakeNextcloud nc;
        nc.putFile("/Urlaub 2026/Ärger & 100%/#1 🏖️.jpg", "x");
        nc.putFile("/Urlaub 2026/Ärger & 100%/tief/er/50%.png", "y");
        nc.putFile("/Urlaub 2026/x.jpg", "z");
        auto dav = client(nc);
        repo.setSelected({"/Urlaub 2026"});
        QCOMPARE(repo.refresh(dav, "/Urlaub 2026", false, kT0).added, 3);
        QCOMPARE(remotePaths(), (QStringList{"/Urlaub 2026/x.jpg", "/Urlaub 2026/Ärger & 100%/#1 🏖️.jpg", "/Urlaub 2026/Ärger & 100%/tief/er/50%.png"}));
        MediaFilter f;
        f.folder = "nextcloud:/Urlaub 2026/Ärger & 100%";
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 2);
        f.folder = "nextcloud:/Urlaub 2026";
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 3);
    }
    void nonMediaIgnored()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/notes.txt", "x");
        nc.putFile("/Fotos/doc.pdf", "x");
        nc.putFile("/Fotos/.hidden.jpg.tmp", "x");
        nc.putFile("/Fotos/ok.JPG", "x");
        auto dav = client(nc);
        repo.setSelected({"/Fotos"});
        QCOMPARE(repo.refresh(dav, "/Fotos", false, kT0).added, 1);
        QCOMPARE(remotePaths(), QStringList{"/Fotos/ok.JPG"});
    }
    void rootFolderSelection()
    {
        FakeNextcloud nc;
        nc.putFile("/top.jpg", "x");
        nc.putFile("/d/in.jpg", "y");
        auto dav = client(nc);
        repo.setSelected({"/"});
        QCOMPARE(repo.refresh(dav, "/", false, kT0).added, 2);
        MediaFilter f;
        f.folder = "nextcloud:";
        QCOMPARE(MediaRepository().list(SortMode::Name, f).size(), 2);
        QCOMPARE(MediaRepository().get(cloudRows()[0].id)->folder.startsWith("nextcloud:"), true);
    }
};

QTEST_GUILESS_MAIN(tst_OnlineFolders)
#include "tst_onlinefolders.moc"
