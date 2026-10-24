#include <KLocalizedString>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpSocket>
#include <QTest>

#include "CloudVideoProxy.h"
#include "FakeNextcloud.h"

namespace {

struct Answer {
    int status = 0;
    QByteArray body;
    QMap<QString, QString> headers;
};

Answer request(const QUrl &url, const QByteArray &method = "GET", const QByteArray &range = {}, int timeoutMs = 6000)
{
    QNetworkAccessManager nam;
    QNetworkRequest req(url);
    req.setTransferTimeout(timeoutMs);
    if (!range.isEmpty()) {
        req.setRawHeader("Range", range);
    }
    QNetworkReply *reply = method == "GET" ? nam.get(req) : nam.sendCustomRequest(req, method);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    Answer a;
    a.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->isOpen()) {
        a.body = reply->readAll();
    }
    for (const auto &[name, value] : reply->rawHeaderPairs()) {
        a.headers.insert(QString::fromLatin1(name).toLower(), QString::fromLatin1(value));
    }
    reply->deleteLater();
    return a;
}

QByteArray pattern(int size)
{
    QByteArray b(size, 0);
    for (int i = 0; i < size; ++i) {
        b[i] = char((i * 7 + i / 251) & 0xff);
    }
    return b;
}

}

class tst_CloudVideoProxy : public QObject
{
    Q_OBJECT
    static std::function<std::unique_ptr<WebDavClient>()> factory(const FakeNextcloud &nc, const QString &pw = "secret")
    {
        return [&nc, pw] { return std::make_unique<WebDavClient>(NextcloudAccount{nc.url(), "alice"}, pw, 3000); };
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void rangeRequestsAreForwarded()
    {
        FakeNextcloud nc;
        const QByteArray data = pattern(300000);
        nc.putFile("/V/clip.mp4", data);
        CloudVideoProxy proxy(factory(nc));
        const QUrl url = proxy.urlFor("/V/clip.mp4");
        QVERIFY(url.isValid());
        QCOMPARE(url.host(), QString("127.0.0.1"));
        QVERIFY(url.path().endsWith("/clip.mp4"));
        const Answer a = request(url, "GET", "bytes=0-99");
        QCOMPARE(a.status, 206);
        QCOMPARE(a.body, data.mid(0, 100));
        QCOMPARE(a.headers["content-range"], QString("bytes 0-99/300000"));
        QCOMPARE(a.headers["accept-ranges"], QString("bytes"));
        QCOMPARE(a.headers["content-type"], QString("video/mp4"));
        const Answer open = request(url, "GET", "bytes=299000-");
        QCOMPARE(open.status, 206);
        QCOMPARE(open.body, data.mid(299000));
        const Answer suffix = request(url, "GET", "bytes=-500");
        QCOMPARE(suffix.status, 206);
        QCOMPARE(suffix.body, data.right(500));
        const Answer middle = request(url, "GET", "bytes=1000-2999");
        QCOMPARE(middle.body, data.mid(1000, 2000));
    }
    void aSlowPlayerDoesNotMakeTheProxyBufferTheWholeFile()
    {
        FakeNextcloud nc;
        nc.putFile("/V/huge.mp4", pattern(60 * 1000 * 1000));
        CloudVideoProxy proxy(factory(nc));
        const QUrl url = proxy.urlFor("/V/huge.mp4");
        QTcpSocket player;
        player.connectToHost(url.host(), quint16(url.port()));
        QVERIFY(player.waitForConnected(3000));
        player.write(QByteArray("GET ") + url.path().toUtf8() + " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=0-\r\n\r\n");
        player.flush();
        player.setReadBufferSize(64 * 1024); // the player reads next to nothing
        QTest::qWait(2500);
        // the proxy stops fetching once its send buffer and the socket buffers are full (a few MB), it does not pull 60 MB
        QVERIFY2(nc.requestCount("GET") < 30, qPrintable(QString("%1 GET requests").arg(nc.requestCount("GET"))));
        player.abort();
        QTest::qWait(300);
    }
    void destroyingTheProxyWhileATransferRunsIsSafe()
    {
        FakeNextcloud nc;
        nc.putFile("/V/long.mp4", pattern(30 * 1000 * 1000));
        auto proxy = std::make_unique<CloudVideoProxy>(factory(nc));
        const QUrl url = proxy->urlFor("/V/long.mp4");
        QTcpSocket player;
        player.connectToHost(url.host(), quint16(url.port()));
        QVERIFY(player.waitForConnected(3000));
        player.write(QByteArray("GET ") + url.path().toUtf8() + " HTTP/1.1\r\nHost: x\r\n\r\n");
        player.flush();
        QTest::qWait(300);
        proxy.reset(); // must neither crash nor hang
        QVERIFY(true);
    }
    void withoutRangeTheWholeFileIsServed()
    {
        FakeNextcloud nc;
        const QByteArray data = pattern(2500000); // more than one internal chunk
        nc.putFile("/V/big.mkv", data);
        CloudVideoProxy proxy(factory(nc));
        const Answer a = request(proxy.urlFor("/V/big.mkv"));
        QCOMPARE(a.status, 200);
        QCOMPARE(a.body.size(), data.size());
        QCOMPARE(a.body, data);
        QCOMPARE(a.headers["content-type"], QString("video/x-matroska"));
    }
    void headReportsSize()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mov", pattern(12345));
        CloudVideoProxy proxy(factory(nc));
        const Answer a = request(proxy.urlFor("/V/clip.mov"), "HEAD");
        QCOMPARE(a.status, 200);
        QCOMPARE(a.headers["content-length"], QString("12345"));
        QCOMPARE(a.headers["accept-ranges"], QString("bytes"));
        QVERIFY(a.body.isEmpty());
    }
    void unknownTokenIs404AndOtherMethods405()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", "x");
        CloudVideoProxy proxy(factory(nc));
        QUrl url = proxy.urlFor("/V/clip.mp4");
        QUrl wrong = url;
        wrong.setPath("/0123456789abcdef0123456789abcdef/clip.mp4");
        QCOMPARE(request(wrong).status, 404);
        QUrl root = url;
        root.setPath("/");
        QCOMPARE(request(root).status, 404);
        QCOMPARE(request(url, "POST").status, 405);
        QCOMPARE(request(url, "DELETE").status, 405);
        QCOMPARE(request(url, "PUT").status, 405);
        QVERIFY(proxy.urlFor("/V/clip.mp4") != proxy.urlFor("/V/clip.mp4")); // every call gets its own unguessable token
    }
    void serverOfflineAnd401Give502NotAHang()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", pattern(1000));
        CloudVideoProxy offline(factory(nc));
        const QUrl u1 = offline.urlFor("/V/clip.mp4");
        nc.setOffline(true);
        QElapsedTimer t;
        t.start();
        QCOMPARE(request(u1, "GET", "bytes=0-9").status, 502);
        QVERIFY(t.elapsed() < 5000);
        nc.setOffline(false);
        CloudVideoProxy wrong(factory(nc, "wrong-password"));
        QCOMPARE(request(wrong.urlFor("/V/clip.mp4"), "GET", "bytes=0-9").status, 502);
        nc.setStatusOverride(500);
        CloudVideoProxy broken(factory(nc));
        QCOMPARE(request(broken.urlFor("/V/clip.mp4"), "HEAD").status, 502);
        nc.setStatusOverride(0);
        CloudVideoProxy missing(factory(nc));
        QCOMPARE(request(missing.urlFor("/V/nothere.mp4"), "GET", "bytes=0-9").status, 404);
    }
    void rangeBeyondEndIs416()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", pattern(1000));
        CloudVideoProxy proxy(factory(nc));
        const QUrl url = proxy.urlFor("/V/clip.mp4");
        const Answer a = request(url, "GET", "bytes=5000-6000");
        QCOMPARE(a.status, 416);
        QCOMPARE(a.headers["content-range"], QString("bytes */1000"));
        const Answer clipped = request(url, "GET", "bytes=900-5000"); // an end beyond the file is clipped
        QCOMPARE(clipped.status, 206);
        QCOMPARE(clipped.body.size(), 100);
        QCOMPARE(request(url, "GET", "bytes=abc").status, 416);
        QCOMPARE(request(url, "GET", "bytes=10-5").status, 416);
    }
    void onlyLoopback()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", "x");
        CloudVideoProxy proxy(factory(nc));
        const QUrl url = proxy.urlFor("/V/clip.mp4");
        QTcpSocket other;
        other.connectToHost("127.0.0.2", quint16(url.port())); // loopback, but not the address the proxy listens on
        QVERIFY(!other.waitForConnected(500));
    }
    void closeAllReleasesThePort()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", "x");
        CloudVideoProxy proxy(factory(nc));
        QCOMPARE(proxy.openPorts(), 0); // nothing listens before the first video
        const QUrl url = proxy.urlFor("/V/clip.mp4");
        QCOMPARE(proxy.openPorts(), 1);
        QCOMPARE(request(url, "GET", "bytes=0-0").status, 206);
        proxy.closeAll();
        QCOMPARE(proxy.openPorts(), 0);
        QTcpSocket s;
        s.connectToHost("127.0.0.1", quint16(url.port()));
        QVERIFY(!s.waitForConnected(500));
        // and it can be used again afterwards
        const QUrl again = proxy.urlFor("/V/clip.mp4");
        QCOMPARE(request(again, "GET", "bytes=0-0").status, 206);
    }
    void authorizationNeverLeavesTheProxy()
    {
        FakeNextcloud nc;
        nc.putFile("/V/clip.mp4", pattern(100));
        CloudVideoProxy proxy(factory(nc));
        const Answer a = request(proxy.urlFor("/V/clip.mp4"), "GET", "bytes=0-9"); // the player sends no credentials
        QCOMPARE(a.status, 206);
        QVERIFY(nc.requests().last().headers.contains("authorization")); // the server saw the proxy's login
        for (auto it = a.headers.cbegin(); it != a.headers.cend(); ++it) {
            QVERIFY2(!it.key().contains("auth") && !it.value().contains("Basic") && !it.value().contains("secret"), qPrintable(it.key()));
        }
    }
    void manyParallelRangeRequests()
    {
        FakeNextcloud nc;
        const QByteArray data = pattern(200000);
        nc.putFile("/V/clip.mp4", data);
        CloudVideoProxy proxy(factory(nc));
        const QUrl url = proxy.urlFor("/V/clip.mp4");
        QNetworkAccessManager nam;
        QList<QNetworkReply *> replies;
        for (int i = 0; i < 20; ++i) {
            QNetworkRequest req(url);
            req.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(i * 1000) + "-" + QByteArray::number(i * 1000 + 999));
            req.setTransferTimeout(8000);
            replies << nam.get(req);
        }
        QTRY_VERIFY_WITH_TIMEOUT(std::all_of(replies.begin(), replies.end(), [](QNetworkReply *r) { return r->isFinished(); }), 10000);
        for (int i = 0; i < 20; ++i) {
            QCOMPARE(replies[i]->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 206);
            QCOMPARE(replies[i]->readAll(), data.mid(i * 1000, 1000));
            replies[i]->deleteLater();
        }
    }
};

QTEST_GUILESS_MAIN(tst_CloudVideoProxy)
#include "tst_cloudvideoproxy.moc"
