#include "NextcloudAccount.h"

namespace {
QString filesRoot(const QString &loginName)
{
    return QStringLiteral("/remote.php/dav/files/") + QString::fromLatin1(QUrl::toPercentEncoding(loginName));
}
}

QUrl NextcloudAccount::davUrl(const QString &remotePath) const
{
    QByteArray encoded = server.toUtf8() + filesRoot(loginName).toLatin1() + '/';
    const QStringList parts = remotePath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
        encoded += QUrl::toPercentEncoding(parts[i]);
        if (i + 1 < parts.size()) {
            encoded += '/';
        }
    }
    if (remotePath.endsWith(QLatin1Char('/')) && !parts.isEmpty()) {
        encoded += '/';
    }
    return QUrl::fromEncoded(encoded);
}

QString NextcloudAccount::remoteFromDav(const QUrl &href) const
{
    const QString path = href.path(QUrl::FullyDecoded);
    const QString marker = QUrl::fromPercentEncoding(filesRoot(loginName).toLatin1());
    const int at = path.indexOf(marker);
    if (at < 0) {
        return {};
    }
    QString rest = path.mid(at + marker.size());
    while (rest.size() > 1 && rest.endsWith(QLatin1Char('/'))) {
        rest.chop(1);
    }
    return rest.isEmpty() ? QStringLiteral("/") : rest;
}
