#include <QTimeZone>
#include "FakeNextcloud.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QTcpSocket>
#include <QUrl>

namespace {

QString parentOf(const QString &path)
{
    if (path == QLatin1String("/")) {
        return path;
    }
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}

QString httpDate(const QDateTime &dt)
{
    return QLocale::c().toString(dt.toUTC(), QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"));
}

QString xml(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('&'), QStringLiteral("&amp;")).replace(QLatin1Char('<'), QStringLiteral("&lt;")).replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    return out;
}

QString reason(int status)
{
    switch (status) {
    case 200: return QStringLiteral("OK");
    case 201: return QStringLiteral("Created");
    case 204: return QStringLiteral("No Content");
    case 206: return QStringLiteral("Partial Content");
    case 207: return QStringLiteral("Multi-Status");
    case 401: return QStringLiteral("Unauthorized");
    case 404: return QStringLiteral("Not Found");
    case 405: return QStringLiteral("Method Not Allowed");
    case 409: return QStringLiteral("Conflict");
    case 412: return QStringLiteral("Precondition Failed");
    default: return QStringLiteral("Status");
    }
}

}

FakeNextcloud::FakeNextcloud(const QString &basePath, QObject *parent)
    : QObject(parent)
    , m_base(basePath)
{
    Q_ASSERT(m_server.listen(QHostAddress::LocalHost, 0));
    connect(&m_server, &QTcpServer::newConnection, this, &FakeNextcloud::onConnection);
}

QString FakeNextcloud::url() const
{
    return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()) + m_base;
}

void FakeNextcloud::setCredentials(const QString &user, const QString &password)
{
    m_user = user;
    m_password = password;
}

void FakeNextcloud::completeLogin(const QString &loginName, const QString &appPassword)
{
    m_loginUser = loginName;
    m_loginPassword = appPassword;
    m_loginDone = true;
    setCredentials(loginName, appPassword);
}

void FakeNextcloud::putFile(const QString &path, const QByteArray &data, const QDateTime &mtime)
{
    for (QString d = parentOf(path); !m_dirs.contains(d); d = parentOf(d)) {
        m_dirs.insert(d);
    }
    m_files.insert(path, File{data, mtime, nextEtag()});
}

int FakeNextcloud::requestCount(const QString &method) const
{
    int n = 0;
    for (const Request &r : m_requests) {
        n += method.isEmpty() || r.method == method;
    }
    return n;
}

QString FakeNextcloud::nextEtag()
{
    return QStringLiteral("etag%1").arg(++m_etagCounter, 6, 16, QLatin1Char('0'));
}

void FakeNextcloud::onConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        if (m_offline) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            QByteArray buffer = socket->property("buffer").toByteArray() + socket->readAll();
            const int headerEnd = buffer.indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                socket->setProperty("buffer", buffer);
                return;
            }
            const QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
            const QList<QByteArray> start = lines.value(0).trimmed().split(' ');
            Request req;
            req.method = QString::fromLatin1(start.value(0));
            const QString target = QString::fromLatin1(start.value(1));
            for (int i = 1; i < lines.size(); ++i) {
                const int colon = lines[i].indexOf(':');
                if (colon > 0) {
                    req.headers.insert(QString::fromLatin1(lines[i].left(colon)).trimmed().toLower(), QString::fromLatin1(lines[i].mid(colon + 1)).trimmed());
                }
            }
            const int length = req.headers.value(QStringLiteral("content-length")).toInt();
            if (buffer.size() - (headerEnd + 4) < length) {
                socket->setProperty("buffer", buffer);
                return;
            }
            req.body = buffer.mid(headerEnd + 4, length);
            socket->setProperty("buffer", QByteArray());
            handle(socket, req, target);
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void FakeNextcloud::handle(QTcpSocket *socket, const Request &requestIn, const QString &rawTarget)
{
    Request request = requestIn;
    QString rawPath = rawTarget.left(rawTarget.indexOf(QLatin1Char('?')) < 0 ? rawTarget.size() : rawTarget.indexOf(QLatin1Char('?')));
    if (!m_base.isEmpty() && rawPath.startsWith(m_base)) {
        rawPath = rawPath.mid(m_base.size());
    }
    request.path = QUrl::fromPercentEncoding(rawPath.toLatin1());
    m_requests.append(request);
    if (m_silent) {
        return;
    }
    const Reply reply = route(request, rawPath);
    QByteArray out = "HTTP/1.1 " + QByteArray::number(reply.status) + ' ' + reason(reply.status).toLatin1() + "\r\n";
    QMap<QString, QString> headers = reply.headers;
    headers.insert(QStringLiteral("Content-Length"), QString::number(reply.body.size()));
    headers.insert(QStringLiteral("Connection"), QStringLiteral("close"));
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        out += it.key().toUtf8() + ": " + it.value().toUtf8() + "\r\n";
    }
    out += "\r\n" + reply.body;
    socket->write(out);
    socket->disconnectFromHost();
}

FakeNextcloud::Reply FakeNextcloud::route(const Request &request, const QString &rawPath)
{
    if (rawPath == QLatin1String("/index.php/login/v2") && request.method == QLatin1String("POST")) {
        if (m_loginStartStatus != 0) {
            return {m_loginStartStatus, {}, m_loginStartBody};
        }
        QJsonObject poll{{"token", "tok123"}, {"endpoint", QString(url() + QStringLiteral("/index.php/login/v2/poll"))}};
        QJsonObject json{{"poll", poll}, {"login", QString(url() + QStringLiteral("/index.php/login/v2/flow/tok123"))}};
        return {200, {{QStringLiteral("Content-Type"), QStringLiteral("application/json")}}, QJsonDocument(json).toJson()};
    }
    if (rawPath == QLatin1String("/index.php/login/v2/poll") && request.method == QLatin1String("POST")) {
        if (!m_loginDone) {
            return {404, {}, {}};
        }
        QJsonObject json{{"server", url()}, {"loginName", m_loginUser}, {"appPassword", m_loginPassword}};
        return {200, {{QStringLiteral("Content-Type"), QStringLiteral("application/json")}}, QJsonDocument(json).toJson()};
    }
    const QString prefix = QStringLiteral("/remote.php/dav/files/") + QString::fromLatin1(QUrl::toPercentEncoding(m_user));
    if (rawPath == prefix || rawPath.startsWith(prefix + QLatin1Char('/'))) {
        if (!authorized(request)) {
            return {401, {{QStringLiteral("WWW-Authenticate"), QStringLiteral("Basic realm=\"fake\"")}}, {}};
        }
        if (m_status != 0) {
            return {m_status, {}, {}};
        }
        QString path = QUrl::fromPercentEncoding(rawPath.mid(prefix.size()).toLatin1());
        while (path.size() > 1 && path.endsWith(QLatin1Char('/'))) {
            path.chop(1);
        }
        return dav(request, path.isEmpty() ? QStringLiteral("/") : path);
    }
    return {404, {}, {}};
}

bool FakeNextcloud::authorized(const Request &request) const
{
    const QString auth = request.headers.value(QStringLiteral("authorization"));
    return auth == QStringLiteral("Basic ") + QString::fromLatin1((m_user + QLatin1Char(':') + m_password).toUtf8().toBase64());
}

bool FakeNextcloud::parentExists(const QString &path) const
{
    return m_dirs.contains(parentOf(path));
}

QStringList FakeNextcloud::children(const QString &dir) const
{
    QStringList out;
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        if (parentOf(it.key()) == dir) {
            out << it.key();
        }
    }
    for (const QString &d : m_dirs) {
        if (d != QLatin1String("/") && parentOf(d) == dir) {
            out << d;
        }
    }
    out.sort();
    return out;
}

QString FakeNextcloud::hrefFor(const QString &path, bool dir) const
{
    QString href = m_base + QStringLiteral("/remote.php/dav/files/") + QString::fromLatin1(QUrl::toPercentEncoding(m_user));
    for (const QString &seg : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        href += QLatin1Char('/') + QString::fromLatin1(QUrl::toPercentEncoding(seg));
    }
    if (dir || path == QLatin1String("/")) {
        href += QLatin1Char('/');
    }
    return href;
}

FakeNextcloud::Reply FakeNextcloud::propfind(const QString &path, int depth)
{
    const bool isDir = m_dirs.contains(path);
    if (!isDir && !m_files.contains(path)) {
        return {404, {}, {}};
    }
    QStringList entries{path};
    if (isDir && depth > 0) {
        entries += children(path);
    }
    QString body = QStringLiteral("<?xml version=\"1.0\"?>\n<d:multistatus xmlns:d=\"DAV:\">");
    for (const QString &p : std::as_const(entries)) {
        const bool dir = m_dirs.contains(p);
        body += QStringLiteral("<d:response><d:href>") + xml(hrefFor(p, dir)) + QStringLiteral("</d:href><d:propstat><d:prop>");
        if (dir) {
            body += QStringLiteral("<d:resourcetype><d:collection/></d:resourcetype><d:getetag>\"dir\"</d:getetag>");
        } else {
            const File &f = m_files[p];
            body += QStringLiteral("<d:resourcetype/><d:getlastmodified>") + httpDate(f.mtime) + QStringLiteral("</d:getlastmodified><d:getcontentlength>")
                + QString::number(f.data.size()) + QStringLiteral("</d:getcontentlength><d:getcontenttype>")
                + (p.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive) ? QStringLiteral("image/jpeg") : QStringLiteral("application/octet-stream"))
                + QStringLiteral("</d:getcontenttype><d:getetag>\"") + f.etag + QStringLiteral("\"</d:getetag>");
        }
        body += QStringLiteral("</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>");
    }
    body += QStringLiteral("</d:multistatus>");
    return {207, {{QStringLiteral("Content-Type"), QStringLiteral("application/xml; charset=utf-8")}}, body.toUtf8()};
}

FakeNextcloud::Reply FakeNextcloud::dav(const Request &request, const QString &path)
{
    const QString m = request.method;
    if (m == QLatin1String("PROPFIND")) {
        return propfind(path, request.headers.value(QStringLiteral("depth"), QStringLiteral("1")) == QLatin1String("0") ? 0 : 1);
    }
    if (m == QLatin1String("GET") || m == QLatin1String("HEAD")) {
        if (!m_files.contains(path)) {
            return {404, {}, {}};
        }
        const File &f = m_files[path];
        Reply r{200, {{QStringLiteral("ETag"), QStringLiteral("\"") + f.etag + QStringLiteral("\""), }, {QStringLiteral("Last-Modified"), httpDate(f.mtime)}}, f.data};
        const QString range = request.headers.value(QStringLiteral("range"));
        if (range.startsWith(QStringLiteral("bytes="))) {
            const QStringList se = range.mid(6).split(QLatin1Char('-'));
            const qint64 from = se.value(0).toLongLong();
            const qint64 to = se.value(1).isEmpty() ? f.data.size() - 1 : qMin<qint64>(se.value(1).toLongLong(), f.data.size() - 1);
            r.status = 206;
            r.body = f.data.mid(from, to - from + 1);
            r.headers.insert(QStringLiteral("Content-Range"), QStringLiteral("bytes %1-%2/%3").arg(from).arg(to).arg(f.data.size()));
        }
        if (m == QLatin1String("HEAD")) {
            r.headers.insert(QStringLiteral("X-Length"), QString::number(r.body.size()));
            r.body.clear();
        }
        return r;
    }
    if (m == QLatin1String("PUT")) {
        if (!parentExists(path) || m_dirs.contains(path)) {
            return {409, {}, {}};
        }
        const bool existed = m_files.contains(path);
        const QString ifMatch = request.headers.value(QStringLiteral("if-match"));
        if (!ifMatch.isEmpty() && (!existed || QString(ifMatch).remove(QLatin1Char('"')) != m_files[path].etag)) {
            return {412, {}, {}};
        }
        if (request.headers.value(QStringLiteral("if-none-match")) == QLatin1String("*") && existed) {
            return {412, {}, {}};
        }
        QDateTime mtime = QDateTime::currentDateTimeUtc();
        if (request.headers.contains(QStringLiteral("x-oc-mtime"))) {
            mtime = QDateTime::fromSecsSinceEpoch(request.headers.value(QStringLiteral("x-oc-mtime")).toLongLong(), QTimeZone::utc());
        }
        const QString etag = nextEtag();
        m_files.insert(path, File{request.body, mtime, etag});
        return {existed ? 204 : 201, {{QStringLiteral("ETag"), QStringLiteral("\"") + etag + QStringLiteral("\"")}, {QStringLiteral("OC-ETag"), QStringLiteral("\"") + etag + QStringLiteral("\"")}}, {}};
    }
    if (m == QLatin1String("MKCOL")) {
        if (m_dirs.contains(path) || m_files.contains(path)) {
            return {405, {}, {}};
        }
        if (!parentExists(path)) {
            return {409, {}, {}};
        }
        m_dirs.insert(path);
        return {201, {}, {}};
    }
    if (m == QLatin1String("DELETE")) {
        if (!exists(path)) {
            return {404, {}, {}};
        }
        m_files.remove(path);
        m_dirs.remove(path);
        const QString below = path + QLatin1Char('/');
        for (auto it = m_files.begin(); it != m_files.end();) {
            it = it.key().startsWith(below) ? m_files.erase(it) : std::next(it);
        }
        for (auto it = m_dirs.begin(); it != m_dirs.end();) {
            it = it->startsWith(below) ? m_dirs.erase(it) : std::next(it);
        }
        return {204, {}, {}};
    }
    if (m == QLatin1String("MOVE")) {
        if (!exists(path)) {
            return {404, {}, {}};
        }
        const QString prefix = QStringLiteral("/remote.php/dav/files/") + QString::fromLatin1(QUrl::toPercentEncoding(m_user));
        QString dest = QUrl::fromPercentEncoding(QUrl(request.headers.value(QStringLiteral("destination"))).path(QUrl::FullyEncoded).toLatin1());
        if (!m_base.isEmpty() && dest.startsWith(m_base)) {
            dest = dest.mid(m_base.size());
        }
        dest = dest.mid(QUrl::fromPercentEncoding(prefix.toLatin1()).size());
        const bool overwrite = request.headers.value(QStringLiteral("overwrite"), QStringLiteral("T")) != QLatin1String("F");
        const bool destExists = exists(dest);
        if (destExists && !overwrite) {
            return {412, {}, {}};
        }
        if (!parentExists(dest)) {
            return {409, {}, {}};
        }
        if (m_files.contains(path)) {
            m_files.insert(dest, m_files.take(path));
        } else {
            m_dirs.remove(path);
            m_dirs.insert(dest);
            const QString below = path + QLatin1Char('/');
            const auto keys = m_files.keys();
            for (const QString &k : keys) {
                if (k.startsWith(below)) {
                    m_files.insert(dest + QLatin1Char('/') + k.mid(below.size()), m_files.take(k));
                }
            }
        }
        return {destExists ? 204 : 201, {}, {}};
    }
    return {405, {}, {}};
}
