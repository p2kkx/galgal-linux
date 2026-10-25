#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <atomic>
#include <QList>
#include <QString>
#include <optional>

#include "NextcloudAccount.h"

struct DavEntry {
    QString path; // decoded, absolute from the user's root ("/Fotos/a.jpg")
    bool isDir = false;
    qint64 size = 0;
    QString contentType, etag; // etag without quotes
    QDateTime modified;        // UTC
};

struct DavResult {
    int status = 0; // 0 = no answer at all (offline, TLS, timeout)
    QByteArray body;
    QString etag;   // from the ETag/OC-ETag header, or the getetag property after stat(); no quotes
    QString error;  // readable, never contains credentials
    QHash<QString, QString> headers; // lower-case names

    bool ok() const { return status >= 200 && status < 300; }
    bool unauthorized() const { return status == 401; }
};

// Blocking WebDAV client for worker threads: every call spins a nested event loop of the calling thread. Network
// problems are results (status 0 / ≥ 400), never exceptions or crashes.
class WebDavClient
{
public:
    WebDavClient(const NextcloudAccount &account, const QString &appPassword, int timeoutMs = 30000);

    const NextcloudAccount &account() const { return m_account; }
    // A running request is aborted (status 0) soon after this flag becomes true; polled from the request's event loop.
    void setCancelFlag(const std::atomic_bool *cancel) { m_cancel = cancel; }

    // Direct children (Depth 1), the folder itself is left out. Empty on any problem; `result` tells which.
    QList<DavEntry> list(const QString &dir, DavResult *result = nullptr);
    DavResult stat(const QString &path); // Depth 0; etag filled
    DavResult get(const QString &path);
    DavResult getRange(const QString &path, qint64 from, qint64 to);
    // X-OC-MTime keeps the modification date; ifMatch (an etag) turns a changed file into status 412.
    DavResult put(const QString &path, const QByteArray &data, std::optional<QDateTime> mtime = {}, const QString &ifMatch = {},
                  bool onlyIfNew = false);
    // Streams `body` (opened for reading, not read into memory) with X-OC-MTime; onlyIfNew: an existing file gives 412.
    DavResult putFile(const QString &path, QIODevice *body, std::optional<QDateTime> mtime = {}, bool onlyIfNew = false);
    DavResult mkcolRecursive(const QString &dir); // an existing folder (405) counts as success (status 200)
    DavResult remove(const QString &path);        // a missing file (404) counts as success (status 204)
    DavResult move(const QString &from, const QString &to, bool overwrite = false);

private:
    DavResult request(const QByteArray &verb, const QUrl &url, const QByteArray &body = {}, const QList<std::pair<QByteArray, QByteArray>> &headers = {},
                      QIODevice *bodyDevice = nullptr);
    QList<DavEntry> parse(const QByteArray &multistatus) const;

    NextcloudAccount m_account;
    QByteArray m_authorization;
    int m_timeoutMs;
    const std::atomic_bool *m_cancel = nullptr;
};
