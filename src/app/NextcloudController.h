#pragma once

#include <QMutex>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <memory>

#include "CloudOps.h"
#include "CloudThumbnails.h"
#include "CloudVideoProxy.h"
#include "CredentialStore.h"
#include "LoginFlowV2.h"
#include "NextcloudAccount.h"

// QML bridge for the Nextcloud account: login, status, online folder selection and actions on cloud pictures. Network
// work runs on worker threads; the app password lives in the credential store and in memory only.
class NextcloudController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)
    Q_PROPERTY(QString loginName READ loginName NOTIFY stateChanged)
    Q_PROPERTY(QString server READ server NOTIFY stateChanged)
    Q_PROPERTY(bool loginRunning READ loginRunning NOTIFY loginRunningChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString downloadFolder READ downloadFolder WRITE setDownloadFolder NOTIFY downloadFolderChanged)
    Q_PROPERTY(bool keepThumbnails READ keepThumbnails WRITE setKeepThumbnails NOTIFY keepThumbnailsChanged)
    Q_PROPERTY(qint64 thumbnailBytes READ thumbnailBytes NOTIFY thumbnailBytesChanged)

public:
    enum State { Disconnected, Connected, Offline, Unauthorized };
    Q_ENUM(State)

    NextcloudController(std::unique_ptr<CredentialStore> store, const QString &cacheDir, const QString &dataDir, QObject *parent = nullptr);
    ~NextcloudController() override;

    // Restores a saved account (the password comes from the credential store unless given). Does not emit accountChanged.
    void setAccount(const NextcloudAccount &account, const QString &password = {});
    NextcloudAccount account() const;
    // A client for the saved account, or nullptr without one. Safe to call from worker threads.
    std::unique_ptr<WebDavClient> makeClient() const;
    CloudThumbnails *cloudThumbnails() { return &m_thumbs; }
    CloudVideoProxy *videoProxy() { return &m_videoProxy; }

    bool connected() const { return m_state != Disconnected; }
    int state() const { return m_state; }
    QString status() const;
    QString loginName() const { return m_account.loginName; }
    QString server() const { return m_account.server; }
    bool loginRunning() const { return m_flow.running(); }
    bool busy() const { return m_busy > 0; }
    QString downloadFolder() const { return m_downloadFolder; }
    void setDownloadFolder(const QString &folder);
    bool keepThumbnails() const { return m_keepThumbnails; }
    void setKeepThumbnails(bool keep);
    qint64 thumbnailBytes() const { return m_thumbs.sizeBytes(); }

    Q_INVOKABLE void login(const QString &server);
    Q_INVOKABLE void cancelLogin();
    // Forgets the account: keychain entry, cloud rows, online folder selection and cached thumbnails are removed;
    // local + cloud rows become plain local rows.
    Q_INVOKABLE void disconnectAccount();
    Q_INVOKABLE void listFolder(const QString &remoteDir);
    Q_INVOKABLE QStringList selectedFolders() const;
    Q_INVOKABLE void setSelectedFolders(const QStringList &remoteFolders); // starts a refresh
    // Lists the selected folders (at most every 10 minutes unless forced).
    Q_INVOKABLE void refreshNow(bool force = true);
    Q_INVOKABLE void refreshIfDue() { refreshNow(false); }
    Q_INVOKABLE void rotate(qint64 mediaId, bool clockwise);
    Q_INVOKABLE void remove(const QList<qint64> &mediaIds, int scope); // CloudOps::DeleteScope
    Q_INVOKABLE void saveLocally(const QList<qint64> &mediaIds);
    // 0 = nothing in the cloud, 1 = at least one picture only in the cloud (permanent), 2 = only local + cloud pictures
    Q_INVOKABLE int cloudKind(const QList<qint64> &mediaIds) const;
    Q_INVOKABLE void clearThumbnails();

Q_SIGNALS:
    void stateChanged();
    void loginRunningChanged();
    void busyChanged();
    void downloadFolderChanged();
    void keepThumbnailsChanged();
    void thumbnailBytesChanged();
    void loginUrlReady(const QUrl &browserUrl); // open it in the browser
    void loginFailed(const QString &message);
    void accountChanged(const NextcloudAccount &account); // persist loginName/server; invalid = disconnected
    void cloudDataChanged();                               // rows changed: models should reload
    void refreshFinished();
    void folderListed(const QString &dir, const QVariantList &entries, bool ok, const QString &error);
    void operationFinished(bool ok, const QString &message);

private:
    struct Snapshot {
        NextcloudAccount account;
        QString password;
    };
    Snapshot snapshot() const;
    void setState(State state);
    void cleanupAfterDisconnect();
    void beginBusy();
    void endBusy();
    template<typename Work> void runOperation(Work work);

    std::unique_ptr<CredentialStore> m_store;
    NextcloudAccount m_account;
    QString m_password;
    mutable QMutex m_lock;
    LoginFlowV2 m_flow;
    CloudThumbnails m_thumbs;
    CloudVideoProxy m_videoProxy;
    State m_state = Disconnected;
    int m_busy = 0;
    int m_generation = 0; // bumped when the account changes: late results of the old account are dropped
    bool m_refreshing = false, m_refreshQueued = false, m_queuedForce = false, m_cleanupPending = false;
    QString m_downloadFolder;
    bool m_keepThumbnails = false;
};
