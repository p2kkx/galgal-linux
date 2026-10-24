#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTest>

#include "FakeNextcloud.h"
#include "MemoryCredentialStore.h"
#include "NextcloudAccount.h"

static int propfindStatus(const QUrl &url, const QString &user, const QString &password)
{
    QNetworkAccessManager nam;
    QNetworkRequest req(url);
    req.setRawHeader("Depth", "0");
    req.setRawHeader("Authorization", "Basic " + (user + ":" + password).toUtf8().toBase64());
    QNetworkReply *reply = nam.sendCustomRequest(req, "PROPFIND");
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    reply->deleteLater();
    return status;
}

class tst_Credentials : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void memoryStoreRoundTrip()
    {
        MemoryCredentialStore store;
        QCOMPARE(store.password("alice@host"), QString());
        QVERIFY(store.setPassword("alice@host", "pw"));
        QCOMPARE(store.password("alice@host"), QString("pw"));
        QVERIFY(store.remove("alice@host"));
        QVERIFY(!store.remove("alice@host"));
        QCOMPARE(store.password("alice@host"), QString());
    }
    void accountDavUrlEncodesSegments()
    {
        NextcloudAccount a{"https://cloud.example.org", "alice"};
        const QUrl u = a.davUrl("/Urlaub 2026/Ärger & 100%/#1.jpg");
        const QString enc = QString::fromLatin1(u.toEncoded());
        QCOMPARE(enc, QString("https://cloud.example.org/remote.php/dav/files/alice/Urlaub%202026/%C3%84rger%20%26%20100%25/%231.jpg"));
        NextcloudAccount sub{"https://h/nextcloud", "bob@x"};
        QVERIFY(QString::fromLatin1(sub.davUrl("/a b").toEncoded()).startsWith("https://h/nextcloud/remote.php/dav/files/bob%40x/a%20b"));
        QCOMPARE(QString::fromLatin1(a.davUrl().toEncoded()), QString("https://cloud.example.org/remote.php/dav/files/alice/"));
    }
    void remoteFromDavDecodes()
    {
        NextcloudAccount a{"https://cloud.example.org", "alice"};
        const QString p = "/Urlaub 2026/Ärger & 100%/#1.jpg";
        QCOMPARE(a.remoteFromDav(a.davUrl(p)), p);
        QCOMPARE(a.remoteFromDav(QUrl::fromEncoded("/remote.php/dav/files/alice/Fotos/")), QString("/Fotos"));
        QCOMPARE(a.remoteFromDav(QUrl::fromEncoded("/remote.php/dav/files/alice/")), QString("/"));
        NextcloudAccount sub{"https://h/nextcloud", "alice"};
        QCOMPARE(sub.remoteFromDav(QUrl::fromEncoded("/nextcloud/remote.php/dav/files/alice/a%20b/c.jpg")), QString("/a b/c.jpg"));
    }
    void fakeServerSpeaksBasicAuth()
    {
        FakeNextcloud nc;
        nc.putFile("/Fotos/a.jpg", "x");
        NextcloudAccount a{nc.url(), "alice"};
        QCOMPARE(propfindStatus(a.davUrl("/Fotos"), "alice", "wrong"), 401);
        QCOMPARE(propfindStatus(a.davUrl("/Fotos"), "", ""), 401);
        QCOMPARE(propfindStatus(a.davUrl("/Fotos"), "alice", "secret"), 207);
        QCOMPARE(propfindStatus(a.davUrl("/missing"), "alice", "secret"), 404);
        QCOMPARE(nc.requestCount("PROPFIND"), 4);
    }
};

QTEST_GUILESS_MAIN(tst_Credentials)
#include "tst_credentials.moc"
