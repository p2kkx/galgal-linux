#include "NextcloudClientConfig.h"

#include <QDir>
#include <QMap>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace {

QString trimSlashes(QString s)
{
    while (s.size() > 1 && s.endsWith(QLatin1Char('/'))) {
        s.chop(1);
    }
    return s;
}

bool isInside(const QString &path, const QString &folder)
{
    return folder == QLatin1String("/") || path == folder || path.startsWith(folder + QLatin1Char('/'));
}

}

QString NextcloudClientConfig::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Nextcloud/nextcloud.cfg");
}

QList<SyncFolder> NextcloudClientConfig::read(const QString &cfgPath)
{
    QList<SyncFolder> out;
    if (!QFileInfo::exists(cfgPath)) {
        return out;
    }
    // The client writes keys like "0\Folders\1\localPath"; QSettings turns the backslashes into groups.
    QSettings cfg(cfgPath, QSettings::IniFormat);
    cfg.beginGroup(QStringLiteral("Accounts"));
    for (const QString &account : cfg.childGroups()) {
        cfg.beginGroup(account);
        const QString server = trimSlashes(cfg.value(QStringLiteral("url")).toString().trimmed());
        QString login = cfg.value(QStringLiteral("dav_user")).toString();
        if (login.isEmpty()) {
            login = cfg.value(QStringLiteral("webflow_user")).toString();
        }
        cfg.beginGroup(QStringLiteral("Folders"));
        for (const QString &folder : cfg.childGroups()) {
            cfg.beginGroup(folder);
            const QString local = trimSlashes(cfg.value(QStringLiteral("localPath")).toString());
            const QString target = trimSlashes(cfg.value(QStringLiteral("targetPath")).toString());
            if (!local.isEmpty() && !server.isEmpty() && !login.isEmpty()) {
                out.append({local, target.isEmpty() ? QStringLiteral("/") : target, server, login});
            }
            cfg.endGroup();
        }
        cfg.endGroup();
        cfg.endGroup();
    }
    return out;
}

QList<SyncFolder> NextcloudClientConfig::forAccount(const QList<SyncFolder> &folders, const QString &server, const QString &loginName)
{
    const auto normal = [](const QString &s) {
        QUrl u(s.trimmed());
        QString path = u.path();
        while (path.endsWith(QLatin1Char('/'))) {
            path.chop(1);
        }
        return u.scheme().toLower() + QStringLiteral("://") + u.host().toLower() + (u.port() > 0 ? QStringLiteral(":%1").arg(u.port()) : QString()) + path;
    };
    QList<SyncFolder> out;
    if (server.trimmed().isEmpty() || loginName.isEmpty()) {
        return out;
    }
    const QString wanted = normal(server);
    for (const SyncFolder &f : folders) {
        if (f.loginName == loginName && normal(f.server) == wanted) {
            out.append(f);
        }
    }
    return out;
}

QString NextcloudClientConfig::remoteFor(const QList<SyncFolder> &folders, const QString &localPath)
{
    const SyncFolder *best = nullptr;
    for (const SyncFolder &f : folders) {
        if (isInside(localPath, f.localPath) && (!best || f.localPath.size() > best->localPath.size())) {
            best = &f;
        }
    }
    if (!best) {
        return {};
    }
    const QString rest = localPath.mid(best->localPath.size());
    return best->remotePath == QLatin1String("/") ? (rest.isEmpty() ? QStringLiteral("/") : rest) : best->remotePath + rest;
}
