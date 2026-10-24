#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include "NextcloudAccount.h"

class QNetworkReply;

// Nextcloud Login Flow v2: POST {server}/index.php/login/v2 → poll endpoint + browser URL, then poll until the user has
// finished in the browser. The app password is only handed out through succeeded(), never logged or stored here.
class LoginFlowV2 : public QObject
{
    Q_OBJECT
public:
    static constexpr int kDefaultPollIntervalMs = 2000;
    static constexpr int kDefaultTimeoutMs = 20 * 60 * 1000;

    explicit LoginFlowV2(QObject *parent = nullptr);
    ~LoginFlowV2() override;

    // "cloud.example.org/" → "https://cloud.example.org"; an explicit http:// stays; empty stays empty.
    static QString normalizeServer(const QString &input);

    void setPollIntervalMs(int ms) { m_pollTimer.setInterval(ms); }
    void setTimeoutMs(int ms) { m_timeoutMs = ms; }
    bool running() const { return m_running; }

    void start(const QString &serverInput);
    void cancel(); // silent: no signal afterwards

Q_SIGNALS:
    void loginUrlReady(const QUrl &browserUrl);
    void succeeded(const NextcloudAccount &account, const QString &appPassword);
    void failed(const QString &message);

private:
    void poll();
    void fail(const QString &message);
    void stop();
    QNetworkRequest request(const QUrl &url) const;

    QNetworkAccessManager m_nam;
    QTimer m_pollTimer, m_timeout;
    QNetworkReply *m_reply = nullptr;
    QString m_token;
    QUrl m_endpoint;
    int m_timeoutMs = kDefaultTimeoutMs;
    bool m_running = false;
};
