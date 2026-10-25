#include "WebDavClient.h"

#include <KLocalizedString>
#include <QEventLoop>
#include <QTimer>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimeZone>
#include <QXmlStreamReader>

namespace {

const QByteArray kPropfindBody =
    "<?xml version=\"1.0\"?><d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/><d:getcontentlength/><d:getcontenttype/>"
    "<d:getlastmodified/><d:getetag/></d:prop></d:propfind>";

QString stripQuotes(QString s)
{
    s = s.trimmed();
    if (s.startsWith(QStringLiteral("W/"))) {
        s = s.mid(2);
    }
    return s.remove(QLatin1Char('"'));
}

QString normalizeDir(QString path)
{
    while (path.size() > 1 && path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    return path.isEmpty() ? QStringLiteral("/") : path;
}

}

WebDavClient::WebDavClient(const NextcloudAccount &account, const QString &appPassword, int timeoutMs)
    : m_account(account)
    , m_authorization("Basic " + (account.loginName + QLatin1Char(':') + appPassword).toUtf8().toBase64())
    , m_timeoutMs(timeoutMs)
{
}

DavResult WebDavClient::request(const QByteArray &verb, const QUrl &url, const QByteArray &body, const QList<std::pair<QByteArray, QByteArray>> &headers,
                                QIODevice *bodyDevice)
{
    QNetworkAccessManager nam;
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", m_authorization);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("galgal-linux"));
    req.setTransferTimeout(m_timeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    for (const auto &[name, value] : headers) {
        req.setRawHeader(name, value);
    }
    QNetworkReply *reply = bodyDevice ? nam.sendCustomRequest(req, verb, bodyDevice) : nam.sendCustomRequest(req, verb, body);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer cancelPoll;
    if (m_cancel) {
        cancelPoll.setInterval(100);
        QObject::connect(&cancelPoll, &QTimer::timeout, reply, [this, reply] {
            if (m_cancel->load()) {
                reply->abort();
            }
        });
        cancelPoll.start();
    }
    loop.exec();

    DavResult result;
    result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->isOpen()) {
        result.body = reply->readAll();
    }
    for (const auto &[name, value] : reply->rawHeaderPairs()) {
        result.headers.insert(QString::fromLatin1(name).toLower(), QString::fromLatin1(value));
    }
    result.etag = stripQuotes(result.headers.value(QStringLiteral("oc-etag"), result.headers.value(QStringLiteral("etag"))));
    if (result.status == 0) {
        result.error = i18n("No answer from the server: %1", reply->errorString());
    } else if (result.status >= 400) {
        result.error = i18n("The server answered with HTTP %1", result.status);
    }
    reply->deleteLater();
    return result;
}

QList<DavEntry> WebDavClient::parse(const QByteArray &multistatus) const
{
    QList<DavEntry> out;
    QXmlStreamReader xml(multistatus);
    DavEntry current;
    bool inResponse = false;
    QUrl href;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QLatin1String("response")) {
                inResponse = true;
                current = DavEntry();
                href.clear();
            } else if (!inResponse) {
                continue;
            } else if (name == QLatin1String("href")) {
                href = QUrl::fromEncoded(xml.readElementText().trimmed().toUtf8());
            } else if (name == QLatin1String("collection")) {
                current.isDir = true;
            } else if (name == QLatin1String("getcontentlength")) {
                current.size = xml.readElementText().toLongLong();
            } else if (name == QLatin1String("getcontenttype")) {
                current.contentType = xml.readElementText().trimmed();
            } else if (name == QLatin1String("getetag")) {
                current.etag = stripQuotes(xml.readElementText());
            } else if (name == QLatin1String("getlastmodified")) {
                QDateTime dt = QLocale::c().toDateTime(xml.readElementText().trimmed(), QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"));
                dt.setTimeZone(QTimeZone::utc());
                current.modified = dt;
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("response") && inResponse) {
            inResponse = false;
            current.path = m_account.remoteFromDav(href);
            if (!current.path.isEmpty()) {
                out.append(current);
            }
        }
    }
    return out;
}

QList<DavEntry> WebDavClient::list(const QString &dir, DavResult *result)
{
    const QString self = normalizeDir(dir);
    DavResult res = request("PROPFIND", m_account.davUrl(self), kPropfindBody, {{"Depth", "1"}, {"Content-Type", "application/xml"}});
    QList<DavEntry> entries;
    if (res.status == 207) {
        for (const DavEntry &e : parse(res.body)) {
            if (e.path != self) {
                entries.append(e);
            }
        }
        std::sort(entries.begin(), entries.end(), [](const DavEntry &a, const DavEntry &b) {
            return a.isDir != b.isDir ? a.isDir : a.path < b.path;
        });
    }
    if (result) {
        *result = res;
    }
    return entries;
}

DavResult WebDavClient::stat(const QString &path)
{
    DavResult res = request("PROPFIND", m_account.davUrl(normalizeDir(path)), kPropfindBody, {{"Depth", "0"}, {"Content-Type", "application/xml"}});
    if (res.status == 207) {
        const QList<DavEntry> entries = parse(res.body);
        if (!entries.isEmpty()) {
            res.etag = entries.first().etag;
        }
    }
    return res;
}

DavResult WebDavClient::get(const QString &path)
{
    return request("GET", m_account.davUrl(path));
}

DavResult WebDavClient::getRange(const QString &path, qint64 from, qint64 to)
{
    return request("GET", m_account.davUrl(path), {}, {{"Range", "bytes=" + QByteArray::number(from) + "-" + QByteArray::number(to)}});
}

DavResult WebDavClient::put(const QString &path, const QByteArray &data, std::optional<QDateTime> mtime, const QString &ifMatch, bool onlyIfNew)
{
    QList<std::pair<QByteArray, QByteArray>> headers{{"Content-Type", "application/octet-stream"}};
    if (mtime) {
        headers.push_back(std::pair<QByteArray, QByteArray>("X-OC-MTime", QByteArray::number(mtime->toSecsSinceEpoch())));
    }
    if (!ifMatch.isEmpty()) {
        headers.push_back(std::pair<QByteArray, QByteArray>("If-Match", "\"" + ifMatch.toUtf8() + "\""));
    }
    if (onlyIfNew) {
        headers.push_back(std::pair<QByteArray, QByteArray>("If-None-Match", "*"));
    }
    return request("PUT", m_account.davUrl(path), data, headers);
}

DavResult WebDavClient::putFile(const QString &path, QIODevice *body, std::optional<QDateTime> mtime, bool onlyIfNew)
{
    QList<std::pair<QByteArray, QByteArray>> headers{{"Content-Type", "application/octet-stream"}};
    if (mtime) {
        headers.push_back(std::pair<QByteArray, QByteArray>("X-OC-MTime", QByteArray::number(mtime->toSecsSinceEpoch())));
    }
    if (onlyIfNew) {
        headers.push_back(std::pair<QByteArray, QByteArray>("If-None-Match", "*"));
    }
    body->seek(0);
    return request("PUT", m_account.davUrl(path), {}, headers, body);
}

DavResult WebDavClient::mkcolRecursive(const QString &dir)
{
    DavResult last;
    last.status = 200;
    QString path;
    for (const QString &segment : dir.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        path += QLatin1Char('/') + segment;
        last = request("MKCOL", m_account.davUrl(path));
        if (last.status == 405) {
            last.status = 200; // exists already
            last.error.clear();
        } else if (!last.ok()) {
            return last;
        }
    }
    return last;
}

DavResult WebDavClient::remove(const QString &path)
{
    DavResult res = request("DELETE", m_account.davUrl(path));
    if (res.status == 404) {
        res.status = 204; // already gone
        res.error.clear();
    }
    return res;
}

DavResult WebDavClient::move(const QString &from, const QString &to, bool overwrite)
{
    return request("MOVE", m_account.davUrl(from), {}, {{"Destination", m_account.davUrl(to).toEncoded()}, {"Overwrite", overwrite ? "T" : "F"}});
}
