#include "KidsMode.h"
#include "NextcloudController.h"

#include <KLocalizedString>
#include <QFile>
#include <QFutureWatcher>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QtConcurrent>

#include "Database.h"
#include "MediaRepository.h"
#include "OnlineFolderRepository.h"

NextcloudController::NextcloudController(std::unique_ptr<CredentialStore> store, const QString &cacheDir, const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_store(std::move(store))
    , m_thumbs(cacheDir, dataDir, [this] { return makeClient(); })
    , m_videoProxy([this] { return makeClient(); })
{
    connect(&m_flow, &LoginFlowV2::loginUrlReady, this, &NextcloudController::loginUrlReady);
    connect(&m_flow, &LoginFlowV2::failed, this, [this](const QString &message) {
        Q_EMIT loginRunningChanged();
        Q_EMIT loginFailed(message);
    });
    connect(&m_flow, &LoginFlowV2::succeeded, this, [this](const NextcloudAccount &account, const QString &appPassword) {
        m_store->setPassword(account.credentialKey(), appPassword);
        setAccount(account, appPassword);
        Q_EMIT loginRunningChanged();
        Q_EMIT accountChanged(account);
        Q_EMIT cloudDataChanged();
    });
}

NextcloudController::~NextcloudController() = default;

NextcloudController::Snapshot NextcloudController::snapshot() const
{
    QMutexLocker lock(&m_lock);
    return {m_account, m_password};
}

std::unique_ptr<WebDavClient> NextcloudController::makeClient() const
{
    const Snapshot s = snapshot();
    if (!s.account.isValid() || s.password.isEmpty()) {
        return nullptr;
    }
    return std::make_unique<WebDavClient>(s.account, s.password);
}

NextcloudAccount NextcloudController::account() const
{
    return snapshot().account;
}

void NextcloudController::setAccount(const NextcloudAccount &account, const QString &password)
{
    QString pw = password;
    if (pw.isEmpty() && account.isValid()) {
        pw = m_store->password(account.credentialKey());
    }
    {
        QMutexLocker lock(&m_lock);
        m_account = account;
        m_password = pw;
    }
    ++m_generation;
    setState(account.isValid() && !pw.isEmpty() ? Connected : Disconnected);
}

void NextcloudController::setState(State state)
{
    m_state = state;
    Q_EMIT stateChanged();
}

QString NextcloudController::status() const
{
    switch (m_state) {
    case Disconnected:
        return i18n("Not connected");
    case Connected:
        return i18n("Connected as %1", m_account.loginName);
    case Offline:
        return i18n("Cannot reach the server. The pictures stay as they are.");
    case Unauthorized:
        return i18n("The server rejected the login (the app password may have been revoked). Please connect again.");
    }
    return {};
}

void NextcloudController::setDownloadFolder(const QString &folder)
{
    if (folder != m_downloadFolder) {
        m_downloadFolder = folder;
        Q_EMIT downloadFolderChanged();
    }
}

void NextcloudController::setKeepThumbnails(bool keep)
{
    if (keep != m_keepThumbnails) {
        m_keepThumbnails = keep;
        m_thumbs.setKeepPermanently(keep);
        Q_EMIT keepThumbnailsChanged();
    }
}

void NextcloudController::beginBusy()
{
    if (m_busy++ == 0) {
        Q_EMIT busyChanged();
    }
}

void NextcloudController::endBusy()
{
    if (--m_busy == 0) {
        Q_EMIT busyChanged();
    }
}

void NextcloudController::login(const QString &server)
{
    m_flow.start(server);
    Q_EMIT loginRunningChanged();
}

void NextcloudController::cancelLogin()
{
    m_flow.cancel();
    Q_EMIT loginRunningChanged();
}

void NextcloudController::disconnectAccount()
{
    if (KidsMode::active()) {
        return;
    }
    m_flow.cancel();
    const NextcloudAccount old = account();
    if (old.isValid()) {
        m_store->remove(old.credentialKey());
    }
    {
        QMutexLocker lock(&m_lock);
        m_account = {};
        m_password.clear();
    }
    ++m_generation;
    m_videoProxy.closeAll(); // no port and no token for a forgotten account
    setState(Disconnected);
    Q_EMIT loginRunningChanged();
    Q_EMIT accountChanged(NextcloudAccount{});
    // A refresh that is still running would put rows back after the cleanup: wait for it (its client is useless now).
    if (m_refreshing) {
        m_cleanupPending = true;
    } else {
        cleanupAfterDisconnect();
    }
}

void NextcloudController::cleanupAfterDisconnect()
{
    m_cleanupPending = false;
    QSqlDatabase db = Database::connection();
    db.transaction();
    QSqlQuery q(db);
    q.exec(QStringLiteral("DELETE FROM media WHERE source = 1"));
    q.exec(QStringLiteral("UPDATE media SET source = 0, remote_path = NULL, remote_etag = NULL, missing_listings = 0 WHERE source = 2"));
    q.exec(QStringLiteral("DELETE FROM online_folders"));
    db.commit();
    m_thumbs.clear();
    Q_EMIT thumbnailBytesChanged();
    Q_EMIT cloudDataChanged();
}

void NextcloudController::listFolder(const QString &remoteDir)
{
    auto *watcher = new QFutureWatcher<QPair<QList<DavEntry>, DavResult>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, remoteDir] {
        const auto [entries, result] = watcher->result();
        watcher->deleteLater();
        QVariantList out;
        for (const DavEntry &e : entries) {
            out.append(QVariantMap{{QStringLiteral("name"), e.path.mid(e.path.lastIndexOf(QLatin1Char('/')) + 1)},
                                   {QStringLiteral("path"), e.path},
                                   {QStringLiteral("isDir"), e.isDir}});
        }
        Q_EMIT folderListed(remoteDir, out, result.status == 207, result.error);
    });
    watcher->setFuture(QtConcurrent::run([this, remoteDir] {
        DavResult result;
        QList<DavEntry> entries;
        if (const auto dav = makeClient()) {
            entries = dav->list(remoteDir, &result);
        } else {
            result.error = i18n("Not connected");
        }
        return QPair<QList<DavEntry>, DavResult>(entries, result);
    }));
}

QStringList NextcloudController::selectedFolders() const
{
    return OnlineFolderRepository().selected();
}

void NextcloudController::setSelectedFolders(const QStringList &remoteFolders)
{
    if (KidsMode::active()) {
        return;
    }
    OnlineFolderRepository().setSelected(remoteFolders);
    refreshNow(true);
}

void NextcloudController::refreshNow(bool force)
{
    if (!account().isValid()) {
        return;
    }
    if (m_refreshing) {
        m_refreshQueued = true;
        m_queuedForce = m_queuedForce || force;
        return;
    }
    m_refreshing = true;
    beginBusy();
    const int generation = m_generation;
    auto *watcher = new QFutureWatcher<OnlineFolderRepository::RefreshResult>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation] {
        const auto r = watcher->result();
        watcher->deleteLater();
        m_refreshing = false;
        endBusy();
        if (m_cleanupPending) {
            cleanupAfterDisconnect(); // the account went away while this ran
            Q_EMIT refreshFinished();
            return;
        }
        if (generation == m_generation) {
            if (!r.failed) {
                setState(Connected);
            } else if (r.status == 401) {
                setState(Unauthorized);
            } else {
                setState(Offline);
            }
            if (r.added + r.updated + r.removed > 0) {
                Q_EMIT cloudDataChanged();
            }
        }
        Q_EMIT refreshFinished();
        if (m_refreshQueued) {
            const bool again = m_queuedForce;
            m_refreshQueued = m_queuedForce = false;
            refreshNow(again);
        }
    });
    watcher->setFuture(QtConcurrent::run([this, force] {
        OnlineFolderRepository::RefreshResult result;
        if (const auto dav = makeClient()) {
            result = OnlineFolderRepository().refreshAll(*dav, force);
        } else {
            result.failed = true;
        }
        return result;
    }));
}

template<typename Work>
void NextcloudController::runOperation(Work work)
{
    beginBusy();
    auto *watcher = new QFutureWatcher<QPair<bool, QString>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const auto [ok, message] = watcher->result();
        watcher->deleteLater();
        endBusy();
        Q_EMIT operationFinished(ok, message);
        Q_EMIT cloudDataChanged();
    });
    watcher->setFuture(QtConcurrent::run([this, work] {
        const auto dav = makeClient();
        if (!dav) {
            return QPair<bool, QString>(false, i18n("Not connected"));
        }
        MediaRepository repo;
        CloudOps ops(*dav, repo, [](const QString &path) { return QFile::moveToTrash(path); });
        return work(ops, repo);
    }));
}

void NextcloudController::rotate(qint64 mediaId, bool clockwise)
{
    if (KidsMode::active()) {
        return;
    }
    runOperation([mediaId, clockwise](CloudOps &ops, MediaRepository &repo) {
        const auto row = repo.get(mediaId);
        if (!row) {
            return QPair<bool, QString>(false, i18n("The picture is no longer in the library."));
        }
        const auto r = ops.rotate(*row, clockwise);
        return QPair<bool, QString>(r.ok, r.error);
    });
}

void NextcloudController::remove(const QList<qint64> &mediaIds, int scope)
{
    if (KidsMode::active()) {
        return;
    }
    runOperation([mediaIds, scope](CloudOps &ops, MediaRepository &repo) {
        int failed = 0;
        QString firstError;
        for (const qint64 id : mediaIds) {
            if (const auto row = repo.get(id)) {
                const auto r = ops.remove(*row, static_cast<CloudOps::DeleteScope>(scope));
                if (!r.ok) {
                    ++failed;
                    firstError = firstError.isEmpty() ? r.error : firstError;
                }
            }
        }
        return QPair<bool, QString>(failed == 0, firstError);
    });
}

void NextcloudController::saveLocally(const QList<qint64> &mediaIds)
{
    if (KidsMode::active()) {
        return;
    }
    const QString dir = m_downloadFolder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : m_downloadFolder;
    runOperation([mediaIds, dir](CloudOps &ops, MediaRepository &repo) {
        int saved = 0;
        QString firstError;
        for (const qint64 id : mediaIds) {
            if (const auto row = repo.get(id); row && row->source == 1) {
                const auto r = ops.saveLocally(*row, dir);
                if (r.ok) {
                    ++saved;
                } else {
                    firstError = firstError.isEmpty() ? r.error : firstError;
                }
            }
        }
        return QPair<bool, QString>(firstError.isEmpty(), firstError.isEmpty() ? i18np("Saved %1 picture to %2", "Saved %1 pictures to %2", saved, dir) : firstError);
    });
}

int NextcloudController::cloudKind(const QList<qint64> &mediaIds) const
{
    int kind = 0;
    MediaRepository repo;
    for (const qint64 id : mediaIds) {
        if (const auto row = repo.get(id)) {
            if (row->source == 1) {
                return 1;
            }
            if (row->source == 2) {
                kind = 2;
            }
        }
    }
    return kind;
}

void NextcloudController::clearThumbnails()
{
    m_thumbs.clear();
    Q_EMIT thumbnailBytesChanged();
}
