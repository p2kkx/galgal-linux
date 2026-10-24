#include "LoginFlowV2.h"

#include <KLocalizedString>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

LoginFlowV2::LoginFlowV2(QObject *parent)
    : QObject(parent)
{
    m_pollTimer.setInterval(kDefaultPollIntervalMs);
    m_pollTimer.setSingleShot(true);
    m_timeout.setSingleShot(true);
    connect(&m_pollTimer, &QTimer::timeout, this, &LoginFlowV2::poll);
    connect(&m_timeout, &QTimer::timeout, this, [this] { fail(i18n("The login was not finished in time.")); });
}

LoginFlowV2::~LoginFlowV2()
{
    stop();
}

QString LoginFlowV2::normalizeServer(const QString &input)
{
    QString s = input.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    if (!s.contains(QStringLiteral("://"))) {
        s.prepend(QStringLiteral("https://"));
    }
    while (s.endsWith(QLatin1Char('/'))) {
        s.chop(1);
    }
    return s;
}

QNetworkRequest LoginFlowV2::request(const QUrl &url) const
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("galgal-linux"));
    req.setTransferTimeout(30000);
    return req;
}

void LoginFlowV2::stop()
{
    m_running = false;
    m_pollTimer.stop();
    m_timeout.stop();
    if (QNetworkReply *r = std::exchange(m_reply, nullptr)) {
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
}

void LoginFlowV2::cancel()
{
    stop();
}

void LoginFlowV2::fail(const QString &message)
{
    stop();
    Q_EMIT failed(message);
}

void LoginFlowV2::start(const QString &serverInput)
{
    stop();
    const QString server = normalizeServer(serverInput);
    if (server.isEmpty()) {
        Q_EMIT failed(i18n("Please enter the server address."));
        return;
    }
    m_running = true;
    m_timeout.start(m_timeoutMs);
    m_reply = m_nam.post(request(QUrl(server + QStringLiteral("/index.php/login/v2"))), QByteArray());
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = std::exchange(m_reply, nullptr);
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            fail(i18n("Cannot reach the server: %1", reply->errorString()));
            return;
        }
        const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject poll = json.value(QStringLiteral("poll")).toObject();
        const QUrl login(json.value(QStringLiteral("login")).toString());
        m_token = poll.value(QStringLiteral("token")).toString();
        m_endpoint = QUrl(poll.value(QStringLiteral("endpoint")).toString());
        if (m_token.isEmpty() || !m_endpoint.isValid() || m_endpoint.isEmpty() || !login.isValid() || login.isEmpty()) {
            fail(i18n("This does not look like a Nextcloud server."));
            return;
        }
        Q_EMIT loginUrlReady(login);
        m_pollTimer.start();
    });
}

void LoginFlowV2::poll()
{
    if (!m_running) {
        return;
    }
    QNetworkRequest req = request(m_endpoint);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    QUrlQuery body;
    body.addQueryItem(QStringLiteral("token"), m_token);
    m_reply = m_nam.post(req, body.toString(QUrl::FullyEncoded).toUtf8());
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = std::exchange(m_reply, nullptr);
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 404) {
            m_pollTimer.start(); // the user has not finished in the browser yet
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            fail(i18n("The login failed: %1", reply->errorString()));
            return;
        }
        const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
        const QString loginName = json.value(QStringLiteral("loginName")).toString();
        const QString appPassword = json.value(QStringLiteral("appPassword")).toString();
        const QString server = normalizeServer(json.value(QStringLiteral("server")).toString());
        if (loginName.isEmpty() || appPassword.isEmpty() || server.isEmpty()) {
            fail(i18n("The server sent an incomplete login answer."));
            return;
        }
        stop();
        Q_EMIT succeeded(NextcloudAccount{server, loginName}, appPassword);
    });
}
