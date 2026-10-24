#include <QTimeZone>
#include <KLocalizedString>
#include <QTest>

#include "FakeNextcloud.h"
#include "WebDavClient.h"

class tst_WebDav : public QObject
{
    Q_OBJECT
    static WebDavClient client(const FakeNextcloud &nc, const QString &password = "secret", int timeoutMs = 5000)
    {
        return WebDavClient(NextcloudAccount{nc.url(), "alice"}, password, timeoutMs);
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void listParsesMultistatus()
    {
        FakeNextcloud nc;
        const QDateTime mtime = QDateTime::fromSecsSinceEpoch(1700000123, QTimeZone::utc());
        nc.putFile("/Fotos/a.jpg", QByteArray(10, 'x'), mtime);
        nc.putFile("/Fotos/Urlaub/b.png", "yy");
        auto dav = client(nc);
        DavResult res;
        const QList<DavEntry> entries = dav.list("/Fotos", &res);
        QVERIFY(res.ok());
        QCOMPARE(res.status, 207);
        QCOMPARE(entries.size(), 2); // the folder itself is not part of the answer
        QCOMPARE(entries[0].path, QString("/Fotos/Urlaub"));
        QVERIFY(entries[0].isDir);
        QCOMPARE(entries[1].path, QString("/Fotos/a.jpg"));
        QVERIFY(!entries[1].isDir);
        QCOMPARE(entries[1].size, 10);
        QCOMPARE(entries[1].contentType, QString("image/jpeg"));
        QCOMPARE(entries[1].modified, mtime);
        QCOMPARE(entries[1].etag, nc.etagOf("/Fotos/a.jpg"));
        QCOMPARE(dav.list("/", nullptr).size(), 1);
        QVERIFY(dav.list("/missing", &res).isEmpty());
        QCOMPARE(res.status, 404);
    }
    void oddPathsRoundTrip_data()
    {
        QTest::addColumn<QString>("base");
        QTest::newRow("plain") << QString();
        QTest::newRow("sub path") << QString("/nextcloud");
    }
    void oddPathsRoundTrip()
    {
        QFETCH(QString, base);
        FakeNextcloud nc(base);
        auto dav = client(nc);
        const QStringList dirs{"/Urlaub 2026", "/Urlaub 2026/Ärger & 100%", "/Urlaub 2026/Ärger & 100%/#1 🏖️"};
        QVERIFY(dav.mkcolRecursive(dirs.last()).ok());
        for (const QString &name : {"a b.jpg", "50%.jpg", "&.jpg", "#.jpg", "ü.jpg", "😀.jpg", "x+y.jpg"}) {
            const QString path = dirs.last() + "/" + name;
            QVERIFY2(dav.put(path, name.toUtf8()).ok(), qPrintable(path));
            QCOMPARE(nc.file(path), name.toUtf8());
            QCOMPARE(dav.get(path).body, name.toUtf8());
        }
        const auto entries = dav.list(dirs.last());
        QCOMPARE(entries.size(), 7);
        for (const DavEntry &e : entries) {
            QVERIFY2(nc.exists(e.path), qPrintable(e.path)); // decoded paths are exactly the server's names
        }
        QVERIFY(dav.remove(dirs.last() + "/50%.jpg").ok());
        QVERIFY(!nc.exists(dirs.last() + "/50%.jpg"));
    }
    void putSendsMtimeAndIfMatch()
    {
        FakeNextcloud nc;
        auto dav = client(nc);
        const QDateTime mtime = QDateTime::fromSecsSinceEpoch(1600000000, QTimeZone::utc());
        DavResult first = dav.put("/a.jpg", "one", mtime);
        QCOMPARE(first.status, 201);
        QVERIFY(!first.etag.isEmpty());
        QCOMPARE(nc.mtimeOf("/a.jpg"), mtime);
        QCOMPARE(nc.requests().last().headers.value("x-oc-mtime"), QString("1600000000"));
        QCOMPARE(dav.put("/a.jpg", "two", mtime, "wrong-etag").status, 412);
        QCOMPARE(nc.file("/a.jpg"), QByteArray("one"));
        const DavResult second = dav.put("/a.jpg", "two", mtime, first.etag);
        QVERIFY(second.ok());
        QVERIFY(second.etag != first.etag);
        QCOMPARE(nc.file("/a.jpg"), QByteArray("two"));
        QCOMPARE(dav.put("/nodir/a.jpg", "x").status, 409);
    }
    void rangeReadsHeader()
    {
        FakeNextcloud nc;
        nc.putFile("/big.jpg", QByteArray(5000, 'z'));
        auto dav = client(nc);
        const DavResult r = dav.getRange("/big.jpg", 0, 1023);
        QCOMPARE(r.status, 206);
        QCOMPARE(r.body.size(), 1024);
    }
    void mkcolRecursiveToleratesExisting()
    {
        FakeNextcloud nc;
        auto dav = client(nc);
        QVERIFY(dav.mkcolRecursive("/a/b/c/d").ok());
        QVERIFY(nc.exists("/a/b/c/d"));
        QVERIFY(dav.mkcolRecursive("/a/b/c/d").ok()); // 405 everywhere counts as success
        QVERIFY(dav.mkcolRecursive("/a/b/x").ok());
        QVERIFY(dav.mkcolRecursive("/").ok());
    }
    void removeToleratesMissing()
    {
        FakeNextcloud nc;
        nc.putFile("/d/a.jpg", "x");
        auto dav = client(nc);
        QVERIFY(dav.remove("/d/a.jpg").ok());
        QVERIFY(dav.remove("/d/a.jpg").ok()); // 404 is fine
        QVERIFY(!nc.exists("/d/a.jpg"));
    }
    void moveRenames()
    {
        FakeNextcloud nc;
        nc.putFile("/d/a b.jpg", "x");
        nc.putFile("/d/other.jpg", "y");
        auto dav = client(nc);
        QVERIFY(dav.move("/d/a b.jpg", "/d/ä.jpg").ok());
        QVERIFY(nc.exists("/d/ä.jpg") && !nc.exists("/d/a b.jpg"));
        QCOMPARE(dav.move("/d/ä.jpg", "/d/other.jpg", false).status, 412);
        QVERIFY(dav.move("/d/ä.jpg", "/d/other.jpg", true).ok());
        QCOMPARE(nc.file("/d/other.jpg"), QByteArray("x"));
    }
    void statGivesEtag()
    {
        FakeNextcloud nc;
        nc.putFile("/a.jpg", "x");
        auto dav = client(nc);
        const DavResult r = dav.stat("/a.jpg");
        QVERIFY(r.ok());
        QCOMPARE(r.etag, nc.etagOf("/a.jpg"));
        QCOMPARE(dav.stat("/nope").status, 404);
    }
    void unauthorizedAndOfflineAreResults()
    {
        FakeNextcloud nc;
        nc.putFile("/a.jpg", "x");
        auto wrong = client(nc, "wrong");
        DavResult res;
        QVERIFY(wrong.list("/", &res).isEmpty());
        QVERIFY(res.unauthorized());
        QVERIFY(!wrong.get("/a.jpg").ok());
        nc.setOffline(true);
        auto dav = client(nc);
        QVERIFY(dav.list("/", &res).isEmpty());
        QCOMPARE(res.status, 0);
        QVERIFY(!res.error.isEmpty());
        QCOMPARE(dav.get("/a.jpg").status, 0);
        QCOMPARE(dav.put("/b.jpg", "x").status, 0);
        nc.setOffline(false);
        nc.setStatusOverride(503);
        QCOMPARE(dav.get("/a.jpg").status, 503);
        QVERIFY(!dav.get("/a.jpg").ok());
    }
    void timeoutIsAResult()
    {
        FakeNextcloud nc;
        nc.setSilent(true);
        auto dav = client(nc, "secret", 300);
        QElapsedTimer t;
        t.start();
        const DavResult r = dav.get("/a.jpg");
        QCOMPARE(r.status, 0);
        QVERIFY(!r.error.isEmpty());
        QVERIFY(t.elapsed() < 3000);
    }
    void passwordIsNotInErrorsOrDefaultOutput()
    {
        FakeNextcloud nc;
        nc.setOffline(true);
        WebDavClient dav(NextcloudAccount{nc.url(), "alice"}, "TOP-SECRET-PW", 2000);
        const DavResult r = dav.get("/a.jpg");
        QVERIFY(!r.error.contains("TOP-SECRET-PW"));
    }
};

QTEST_GUILESS_MAIN(tst_WebDav)
#include "tst_webdav.moc"
