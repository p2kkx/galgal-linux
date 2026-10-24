#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QTcpServer>
#include <QThreadPool>
#include <QUrl>
#include <atomic>
#include <functional>
#include <memory>

#include "WebDavClient.h"

// Lets a media player stream a video from Nextcloud: a tiny HTTP server on 127.0.0.1 that answers GET/HEAD with Range like a
// normal file server and fetches the bytes with the account's credentials (Basic auth), so neither the player nor anything
// else ever sees them. Every urlFor() call gets its own random token. Nothing listens until the first video is requested.
class CloudVideoProxy : public QObject
{
    Q_OBJECT
public:
    explicit CloudVideoProxy(std::function<std::unique_ptr<WebDavClient>()> clientFactory, QObject *parent = nullptr);
    ~CloudVideoProxy() override;

    // http://127.0.0.1:<port>/<token>/<file name>; empty URL if the listener cannot start
    QUrl urlFor(const QString &remotePath);
    // Stops listening, forgets all tokens and waits for running transfers.
    void closeAll();
    int openPorts() const { return m_server.isListening() ? 1 : 0; }

private:
    struct Connection {
        QByteArray buffer;
        std::shared_ptr<std::atomic_bool> closed = std::make_shared<std::atomic_bool>(false);
    };

    void onConnection();
    void onReadyRead(QTcpSocket *socket);
    void respond(QTcpSocket *socket, int status, const QMap<QString, QString> &headers, const QByteArray &body = {});
    using Pending = std::shared_ptr<std::atomic<qint64>>; // bytes handed to the socket and not yet sent to the player
    void serve(const QPointer<QTcpSocket> &socket, const std::shared_ptr<std::atomic_bool> &closed, const Pending &pending, const QString &remotePath,
               const QByteArray &method, const QByteArray &rangeHeader, int generation);
    void write(const QPointer<QTcpSocket> &socket, const QByteArray &data, bool close, const Pending &pending = {});
    qint64 totalSize(const QString &remotePath, int *status);

    std::function<std::unique_ptr<WebDavClient>()> m_factory;
    QTcpServer m_server;
    QHash<QString, QString> m_tokens; // token → remote path
    QHash<QTcpSocket *, Connection> m_connections;
    QMutex m_sizeLock;
    QHash<QString, qint64> m_sizes;
    std::atomic_int m_generation{0};
    QThreadPool m_pool; // last: destroyed first, and its destructor waits for workers that still use the members above
};
