#include <KLocalizedString>
#include <QSignalSpy>
#include <QTest>

#include "FakeNextcloud.h"
#include "LoginFlowV2.h"

static QStringList s_log;
static void collect(QtMsgType, const QMessageLogContext &, const QString &msg)
{
    s_log << msg;
}

class tst_LoginFlow : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }

    void loginSucceedsAfterBrowser()
    {
        FakeNextcloud nc;
        LoginFlowV2 flow;
        flow.setPollIntervalMs(30);
        QSignalSpy url(&flow, &LoginFlowV2::loginUrlReady);
        QSignalSpy ok(&flow, &LoginFlowV2::succeeded);
        QSignalSpy bad(&flow, &LoginFlowV2::failed);
        flow.start(nc.url());
        QTRY_COMPARE_WITH_TIMEOUT(url.size(), 1, 5000);
        QVERIFY(url[0][0].toUrl().toString().startsWith(nc.url()));
        QTRY_VERIFY_WITH_TIMEOUT(nc.requestCount("POST") >= 3, 5000); // start + at least two polls, browser not done
        QCOMPARE(ok.size(), 0);
        nc.completeLogin("alice", "app-pw-123");
        QTRY_COMPARE_WITH_TIMEOUT(ok.size(), 1, 5000);
        const auto account = ok[0][0].value<NextcloudAccount>();
        QCOMPARE(account.server, nc.url());
        QCOMPARE(account.loginName, QString("alice"));
        QCOMPARE(ok[0][1].toString(), QString("app-pw-123"));
        QCOMPARE(bad.size(), 0);
    }
    void cancelStopsPolling()
    {
        FakeNextcloud nc;
        LoginFlowV2 flow;
        flow.setPollIntervalMs(20);
        QSignalSpy url(&flow, &LoginFlowV2::loginUrlReady);
        QSignalSpy any(&flow, &LoginFlowV2::succeeded);
        QSignalSpy bad(&flow, &LoginFlowV2::failed);
        flow.start(nc.url());
        QTRY_COMPARE_WITH_TIMEOUT(url.size(), 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(nc.requestCount("POST") >= 3, 5000);
        flow.cancel();
        QTest::qWait(100); // a request that was already on its way may still arrive
        const int before = nc.requestCount("POST");
        nc.completeLogin("alice", "x");
        QTest::qWait(200);
        QCOMPARE(nc.requestCount("POST"), before);
        QCOMPARE(any.size(), 0);
        QCOMPARE(bad.size(), 0);
        QVERIFY(!flow.running());
    }
    void unreachableServerFails()
    {
        FakeNextcloud nc;
        nc.setOffline(true);
        LoginFlowV2 flow;
        QSignalSpy bad(&flow, &LoginFlowV2::failed);
        flow.start(nc.url());
        QTRY_COMPARE_WITH_TIMEOUT(bad.size(), 1, 5000);
        QVERIFY(!bad[0][0].toString().isEmpty());
        QVERIFY(!flow.running());
    }
    void notANextcloudFails()
    {
        FakeNextcloud nc;
        nc.setLoginStartResponse(200, "<html>hello</html>");
        LoginFlowV2 flow;
        QSignalSpy bad(&flow, &LoginFlowV2::failed);
        flow.start(nc.url());
        QTRY_COMPARE_WITH_TIMEOUT(bad.size(), 1, 5000);
        nc.setLoginStartResponse(404, {});
        flow.start(nc.url());
        QTRY_COMPARE_WITH_TIMEOUT(bad.size(), 2, 5000);
    }
    void timeoutFails()
    {
        FakeNextcloud nc;
        LoginFlowV2 flow;
        flow.setPollIntervalMs(20);
        flow.setTimeoutMs(250);
        QSignalSpy bad(&flow, &LoginFlowV2::failed);
        flow.start(nc.url());
        QTRY_COMPARE_WITH_TIMEOUT(bad.size(), 1, 5000);
        QVERIFY(!flow.running());
    }
    void urlNormalisation()
    {
        QCOMPARE(LoginFlowV2::normalizeServer("cloud.example.org/"), QString("https://cloud.example.org"));
        QCOMPARE(LoginFlowV2::normalizeServer("  https://h/nextcloud// "), QString("https://h/nextcloud"));
        QCOMPARE(LoginFlowV2::normalizeServer("http://127.0.0.1:8080"), QString("http://127.0.0.1:8080"));
        QCOMPARE(LoginFlowV2::normalizeServer(""), QString());
    }
    void passwordNeverLogged()
    {
        s_log.clear();
        const auto old = qInstallMessageHandler(collect);
        {
            FakeNextcloud nc;
            LoginFlowV2 flow;
            flow.setPollIntervalMs(20);
            QSignalSpy ok(&flow, &LoginFlowV2::succeeded);
            flow.start(nc.url());
            QTRY_VERIFY_WITH_TIMEOUT(nc.requestCount("POST") >= 2, 5000);
            nc.completeLogin("alice", "SECRET-APP-PASSWORD");
            QTRY_COMPARE_WITH_TIMEOUT(ok.size(), 1, 5000);
        }
        qInstallMessageHandler(old);
        for (const QString &m : std::as_const(s_log)) {
            QVERIFY2(!m.contains("SECRET-APP-PASSWORD"), qPrintable(m));
        }
    }
};

QTEST_GUILESS_MAIN(tst_LoginFlow)
#include "tst_loginflow.moc"
