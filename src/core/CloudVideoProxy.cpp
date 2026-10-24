#include "CloudVideoProxy.h"

#include <QFileInfo>
#include <QHostAddress>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QThread>
#include <QtConcurrent>

namespace {

constexpr qint64 kChunk = 1 << 20;
constexpr qint64 kMaxPending = 4 << 20; // bytes queued for the player before the transfer waits
constexpr qint64 kMaxRequestBytes = 16 * 1024;

QString reasonFor(int status)
{
    switch (status) {
    case 200: return QStringLiteral("OK");
    case 206: return QStringLiteral("Partial Content");
    case 404: return QStringLiteral("Not Found");
    case 405: return QStringLiteral("Method Not Allowed");
    case 416: return QStringLiteral("Range Not Satisfiable");
    case 502: return QStringLiteral("Bad Gateway");
    default: return QStringLiteral("Error");
    }
}

QString contentTypeFor(const QString &name)
{
    const QString ext = QFileInfo(name).suffix().toLower();
    static const QHash<QString, QString> types{{QStringLiteral("mp4"), QStringLiteral("video/mp4")},
                                               {QStringLiteral("m4v"), QStringLiteral("video/x-m4v")},
                                               {QStringLiteral("mov"), QStringLiteral("video/quicktime")},
                                               {QStringLiteral("mkv"), QStringLiteral("video/x-matroska")},
                                               {QStringLiteral("webm"), QStringLiteral("video/webm")},
                                               {QStringLiteral("3gp"), QStringLiteral("video/3gpp")}};
    return types.value(ext, QStringLiteral("application/octet-stream"));
}

// "bytes=a-b", "bytes=a-", "bytes=-n" → inclusive [from, to] inside [0, total); false if not satisfiable
bool parseRange(const QByteArray &header, qint64 total, qint64 *from, qint64 *to)
{
    if (!header.startsWith("bytes=") || header.contains(',')) {
        return false;
    }
    const QList<QByteArray> parts = header.mid(6).trimmed().split('-');
    if (parts.size() != 2) {
        return false;
    }
    bool okA = true, okB = true;
    if (parts[0].isEmpty()) { // suffix
        const qint64 n = parts[1].toLongLong(&okB);
        if (!okB || n <= 0) {
            return false;
        }
        *from = qMax<qint64>(0, total - n);
        *to = total - 1;
    } else {
        *from = parts[0].toLongLong(&okA);
        *to = parts[1].isEmpty() ? total - 1 : parts[1].toLongLong(&okB);
        if (!okA || !okB) {
            return false;
        }
        *to = qMin(*to, total - 1);
    }
    return *from >= 0 && *from < total && *from <= *to;
}

}

CloudVideoProxy::CloudVideoProxy(std::function<std::unique_ptr<WebDavClient>()> clientFactory, QObject *parent)
    : QObject(parent)
    , m_factory(std::move(clientFactory))
{
    m_pool.setMaxThreadCount(6);
    connect(&m_server, &QTcpServer::newConnection, this, &CloudVideoProxy::onConnection);
}

CloudVideoProxy::~CloudVideoProxy()
{
    closeAll();
    m_pool.waitForDone(); // no timeout: a worker must not outlive the members it uses
}

QUrl CloudVideoProxy::urlFor(const QString &remotePath)
{
    if (!m_server.isListening() && !m_server.listen(QHostAddress::LocalHost, 0)) {
        return {};
    }
    QByteArray raw(16, 0);
    QRandomGenerator::securelySeeded().fillRange(reinterpret_cast<quint32 *>(raw.data()), raw.size() / 4);
    const QString token = QString::fromLatin1(raw.toHex());
    m_tokens.insert(token, remotePath);
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(QStringLiteral("127.0.0.1"));
    url.setPort(m_server.serverPort());
    url.setPath(QLatin1Char('/') + token + QLatin1Char('/') + remotePath.mid(remotePath.lastIndexOf(QLatin1Char('/')) + 1));
    return url;
}

void CloudVideoProxy::closeAll()
{
    ++m_generation;
    m_server.close();
    for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
        *it->closed = true;
        it.key()->abort();
    }
    m_connections.clear();
    m_tokens.clear();
    m_pool.waitForDone(5000);
    QMutexLocker lock(&m_sizeLock);
    m_sizes.clear();
}

void CloudVideoProxy::onConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        socket->setParent(this);
        m_connections.insert(socket, {});
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            if (const auto it = m_connections.find(socket); it != m_connections.end()) {
                *it->closed = true;
                m_connections.erase(it);
            }
            socket->deleteLater();
        });
    }
}

void CloudVideoProxy::respond(QTcpSocket *socket, int status, const QMap<QString, QString> &headers, const QByteArray &body)
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reasonFor(status).toLatin1() + "\r\n";
    QMap<QString, QString> h = headers;
    if (!h.contains(QStringLiteral("Content-Length"))) {
        h.insert(QStringLiteral("Content-Length"), QString::number(body.size()));
    }
    h.insert(QStringLiteral("Connection"), QStringLiteral("close"));
    for (auto it = h.cbegin(); it != h.cend(); ++it) {
        out += it.key().toLatin1() + ": " + it.value().toLatin1() + "\r\n";
    }
    out += "\r\n" + body;
    socket->write(out);
    socket->disconnectFromHost();
}

void CloudVideoProxy::onReadyRead(QTcpSocket *socket)
{
    const auto it = m_connections.find(socket);
    if (it == m_connections.end()) {
        return;
    }
    it->buffer += socket->readAll();
    const int end = it->buffer.indexOf("\r\n\r\n");
    if (end < 0) {
        if (it->buffer.size() > kMaxRequestBytes) {
            respond(socket, 405, {});
        }
        return;
    }
    const QList<QByteArray> lines = it->buffer.left(end).split('\n');
    const QList<QByteArray> start = lines.value(0).trimmed().split(' ');
    const QByteArray method = start.value(0);
    const QString path = QString::fromLatin1(start.value(1)).section(QLatin1Char('?'), 0, 0);
    QByteArray range;
    for (int i = 1; i < lines.size(); ++i) {
        const int colon = lines[i].indexOf(':');
        if (colon > 0 && lines[i].left(colon).trimmed().toLower() == "range") {
            range = lines[i].mid(colon + 1).trimmed();
        }
    }
    const auto closed = it->closed;
    it->buffer.clear();
    if (method != "GET" && method != "HEAD") {
        respond(socket, 405, {{QStringLiteral("Allow"), QStringLiteral("GET, HEAD")}});
        return;
    }
    const QStringList segments = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const auto remote = segments.isEmpty() ? m_tokens.constEnd() : m_tokens.constFind(segments.first());
    if (remote == m_tokens.constEnd()) {
        respond(socket, 404, {});
        return;
    }
    const QString remotePath = remote.value();
    const int generation = m_generation.load();
    QPointer<QTcpSocket> guarded(socket);
    const auto pending = std::make_shared<std::atomic<qint64>>(0);
    (void)QtConcurrent::run(&m_pool, [this, guarded, closed, pending, remotePath, method, range, generation] { serve(guarded, closed, pending, remotePath, method, range, generation); });
}

void CloudVideoProxy::write(const QPointer<QTcpSocket> &socket, const QByteArray &data, bool close, const Pending &pending)
{
    if (pending) {
        pending->fetch_add(data.size());
    }
    QMetaObject::invokeMethod(
        this,
        [socket, data, close, pending] {
            if (!socket) {
                if (pending) {
                    pending->fetch_sub(data.size());
                }
                return;
            }
            if (pending && !socket->property("galgalPendingHooked").toBool()) {
                socket->setProperty("galgalPendingHooked", true);
                connect(socket, &QIODevice::bytesWritten, socket, [pending](qint64 n) { pending->fetch_sub(n); });
            }
            socket->write(data);
            if (close) {
                socket->disconnectFromHost();
            }
        },
        Qt::QueuedConnection);
}

qint64 CloudVideoProxy::totalSize(const QString &remotePath, int *status)
{
    {
        QMutexLocker lock(&m_sizeLock);
        if (m_sizes.contains(remotePath)) {
            *status = 200;
            return m_sizes.value(remotePath);
        }
    }
    const auto dav = m_factory ? m_factory() : nullptr;
    if (!dav) {
        *status = 502;
        return -1;
    }
    const DavResult probe = dav->getRange(remotePath, 0, 0); // "Content-Range: bytes 0-0/<total>"
    if (probe.status == 404) {
        *status = 404;
        return -1;
    }
    qint64 total = -1;
    if (probe.status == 206) {
        total = probe.headers.value(QStringLiteral("content-range")).section(QLatin1Char('/'), 1).toLongLong();
    } else if (probe.status == 200) {
        total = probe.body.size();
    }
    if (total < 0) {
        *status = 502;
        return -1;
    }
    QMutexLocker lock(&m_sizeLock);
    m_sizes.insert(remotePath, total);
    *status = 200;
    return total;
}

void CloudVideoProxy::serve(const QPointer<QTcpSocket> &socket, const std::shared_ptr<std::atomic_bool> &closed, const Pending &pending, const QString &remotePath,
                            const QByteArray &method, const QByteArray &rangeHeader, int generation)
{
    const auto header = [](int status, const QMap<QString, QString> &h) {
        QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reasonFor(status).toLatin1() + "\r\n";
        for (auto it = h.cbegin(); it != h.cend(); ++it) {
            out += it.key().toLatin1() + ": " + it.value().toLatin1() + "\r\n";
        }
        out += "Connection: close\r\n\r\n";
        return out;
    };
    const auto fail = [&](int status, QMap<QString, QString> h = {}) {
        h.insert(QStringLiteral("Content-Length"), QStringLiteral("0"));
        write(socket, header(status, h), true);
    };
    int status = 0;
    const qint64 total = totalSize(remotePath, &status);
    if (total < 0) {
        fail(status);
        return;
    }
    const QString type = contentTypeFor(remotePath);
    QMap<QString, QString> common{{QStringLiteral("Accept-Ranges"), QStringLiteral("bytes")}, {QStringLiteral("Content-Type"), type}};
    if (method == "HEAD") {
        common.insert(QStringLiteral("Content-Length"), QString::number(total));
        write(socket, header(200, common), true);
        return;
    }
    qint64 from = 0, to = total - 1;
    const bool ranged = !rangeHeader.isEmpty();
    if (ranged && !parseRange(rangeHeader, total, &from, &to)) {
        fail(416, {{QStringLiteral("Content-Range"), QStringLiteral("bytes */%1").arg(total)}});
        return;
    }
    if (ranged) {
        common.insert(QStringLiteral("Content-Range"), QStringLiteral("bytes %1-%2/%3").arg(from).arg(to).arg(total));
    }
    common.insert(QStringLiteral("Content-Length"), QString::number(to - from + 1));
    const auto dav = m_factory ? m_factory() : nullptr;
    if (!dav) {
        fail(502);
        return;
    }
    // the first chunk decides the status; later chunks that fail end the transfer (the player asks again)
    bool first = true;
    for (qint64 at = from; at <= to; at += kChunk) {
        // a player that reads slowly (or is paused) must not make us pull the whole file into memory
        while (pending->load() > kMaxPending && !closed->load() && generation == m_generation.load()) {
            QThread::msleep(15);
        }
        if (closed->load() || generation != m_generation.load()) {
            return;
        }
        const qint64 last = qMin(at + kChunk - 1, to);
        const DavResult part = dav->getRange(remotePath, at, last);
        if (!part.ok() || part.body.size() != last - at + 1) {
            if (first) {
                fail(part.status == 404 ? 404 : 502);
            } else {
                write(socket, {}, true);
            }
            return;
        }
        write(socket, (first ? header(ranged ? 206 : 200, common) : QByteArray()) + part.body, last == to, pending);
        first = false;
    }
}
