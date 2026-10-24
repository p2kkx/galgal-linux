#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <atomic>

#include "AlbumRepository.h"

class NextcloudController;

// QML bridge for albums. Changes go to the database at once; the Nextcloud sync of the album files runs in the background
// (after a change, on demand and every 10 minutes) and never blocks or loses anything when the server is away.
class AlbumController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qint64 lastUsedAlbum READ lastUsedAlbum NOTIFY albumsChanged)
    Q_PROPERTY(int syncState READ syncState NOTIFY syncStateChanged)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY syncStateChanged)
    Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged)
    Q_PROPERTY(QString collectionsFolder READ collectionsFolder WRITE setCollectionsFolder NOTIFY folderSettingsChanged)
    Q_PROPERTY(QString uploadsFolder READ uploadsFolder WRITE setUploadsFolder NOTIFY folderSettingsChanged)

public:
    enum SyncState { SyncNoAccount, SyncIdle, SyncRunning, SyncOffline, SyncUnauthorized, SyncError };
    Q_ENUM(SyncState)

    explicit AlbumController(NextcloudController *nextcloud, QObject *parent = nullptr);

    qint64 lastUsedAlbum() const { return AlbumRepository().lastUsedAlbum(); }
    int syncState() const { return m_state; }
    QString syncStatus() const;
    // Folders in Nextcloud, relative to the user's root ("galgal-collections", "galgal-uploads").
    QString collectionsFolder() const { return m_collections; }
    void setCollectionsFolder(const QString &folder);
    QString uploadsFolder() const { return m_uploads; }
    void setUploadsFolder(const QString &folder);
    bool exporting() const { return m_exporting; }
    void setSyncDelayMs(int ms) { m_debounce.setInterval(ms); } // tests

    Q_INVOKABLE qint64 createAlbum(const QString &name); // 0 for an empty name
    Q_INVOKABLE void renameAlbum(qint64 albumId, const QString &name);
    // Pictures that are only on this computer first need a decision (signal); the rest is added at once.
    Q_INVOKABLE void addToAlbum(qint64 albumId, const QList<qint64> &mediaIds);
    Q_INVOKABLE void decideLocalOnly(qint64 albumId, const QList<qint64> &mediaIds, bool upload);
    Q_INVOKABLE void removeFromAlbum(qint64 albumId, const QList<qint64> &mediaIds);
    // alsoFiles: the member pictures are handed to deleteFilesRequested, the normal delete dialogs do the rest.
    Q_INVOKABLE void deleteAlbum(qint64 albumId, bool alsoFiles);
    Q_INVOKABLE int unavailableCount(qint64 albumId) const;
    Q_INVOKABLE QStringList unavailableNames(qint64 albumId) const;
    Q_INVOKABLE QString albumName(qint64 albumId) const;
    Q_INVOKABLE QStringList albumModelNames() const;
    Q_INVOKABLE QList<qint64> albumIds() const; // same order as albumModelNames()
    Q_INVOKABLE void exportToFolder(qint64 albumId, const QString &targetDir);
    Q_INVOKABLE void exportToZip(qint64 albumId, const QString &zipPath);
    Q_INVOKABLE void cancelExport() { m_cancelExport = true; }
    Q_INVOKABLE void syncNow();

Q_SIGNALS:
    void albumsChanged();
    void syncStateChanged();
    void folderSettingsChanged();
    void syncFinished();
    void exportingChanged();
    void exportProgress(int done, int total);
    void exportFinished(bool ok, const QString &message);
    void localOnlyDecisionNeeded(qint64 albumId, const QList<qint64> &mediaIds);
    void deleteFilesRequested(const QList<qint64> &mediaIds);
    void message(const QString &text);
    void cloudDataChanged(); // an upload linked rows to the cloud: models should reload

private:
    void scheduleSync();
    void runSync();
    void runExport(qint64 albumId, const QString &target, bool zip);
    void setState(SyncState state, const QString &detail = {});

    NextcloudController *m_nextcloud;
    QTimer m_debounce, m_periodic;
    SyncState m_state = SyncNoAccount;
    QString m_detail;
    QString m_collections = QStringLiteral("galgal-collections");
    QString m_uploads = QStringLiteral("galgal-uploads");
    bool m_running = false, m_again = false;
    bool m_exporting = false;
    std::atomic_bool m_cancelExport{false};
};
