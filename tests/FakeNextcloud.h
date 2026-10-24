#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QTimeZone>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTcpServer>

// A tiny in-process Nextcloud: Login Flow v2 and WebDAV on 127.0.0.1. It runs in the test's event loop, so blocking
// clients that spin a nested QEventLoop work against it.
class FakeNextcloud : public QObject
{
    Q_OBJECT
public:
    struct Request {
        QString method, path; // path: decoded, relative to the user's root for WebDAV, else the raw URL path
        QMap<QString, QString> headers; // lower-case names
        QByteArray body;
    };

    explicit FakeNextcloud(const QString &basePath = {}, QObject *parent = nullptr);

    QString url() const; // http://127.0.0.1:<port><basePath>
    void setCredentials(const QString &user, const QString &password);
    QString user() const { return m_user; }
    // The browser step of Login Flow v2 is done: the next poll returns these credentials.
    void completeLogin(const QString &loginName, const QString &appPassword);

    void putFile(const QString &path, const QByteArray &data, const QDateTime &mtime = QDateTime::fromSecsSinceEpoch(1700000000, QTimeZone::utc()));
    QByteArray file(const QString &path) const { return m_files.value(path).data; }
    bool exists(const QString &path) const { return m_files.contains(path) || m_dirs.contains(path); }
    QDateTime mtimeOf(const QString &path) const { return m_files.value(path).mtime; }
    QString etagOf(const QString &path) const { return m_files.value(path).etag; }
    QStringList files() const { return m_files.keys(); }

    // Answer of the very first Login Flow request (e.g. a server that is not a Nextcloud); status 0 = default behaviour
    void setLoginStartResponse(int status, const QByteArray &body) { m_loginStartStatus = status; m_loginStartBody = body; }
    void setOffline(bool offline) { m_offline = offline; } // connections are closed at once
    void setStatusOverride(int status) { m_status = status; } // every WebDAV request answers with this status, 0 = off
    void setSilent(bool silent) { m_silent = silent; }      // accept but never answer (timeouts)
    int requestCount(const QString &method = {}) const;
    QList<Request> requests() const { return m_requests; }
    void clearRequests() { m_requests.clear(); }

private:
    struct File {
        QByteArray data;
        QDateTime mtime;
        QString etag;
    };
    struct Reply {
        int status = 200;
        QMap<QString, QString> headers;
        QByteArray body;
    };

    void onConnection();
    void handle(QTcpSocket *socket, const Request &request, const QString &rawPath);
    Reply route(const Request &request, const QString &rawPath);
    Reply dav(const Request &request, const QString &path);
    Reply propfind(const QString &path, int depth);
    QString nextEtag();
    QString hrefFor(const QString &path, bool dir) const;
    bool authorized(const Request &request) const;
    QStringList children(const QString &dir) const;
    bool parentExists(const QString &path) const;

    QTcpServer m_server;
    QString m_base, m_user = "alice", m_password = "secret";
    QMap<QString, File> m_files;
    QSet<QString> m_dirs = {QStringLiteral("/")};
    QList<Request> m_requests;
    QString m_loginUser, m_loginPassword;
    bool m_loginDone = false;
    bool m_offline = false, m_silent = false;
    int m_status = 0;
    int m_loginStartStatus = 0;
    QByteArray m_loginStartBody;
    int m_etagCounter = 0;
};
