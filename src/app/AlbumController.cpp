#include "KidsMode.h"
#include "AlbumController.h"

#include <KLocalizedString>
#include <QFutureWatcher>
#include <QStandardPaths>
#include <QtConcurrent>

#include "AlbumExporter.h"
#include "AlbumUploader.h"
#include "CollectionSync.h"
#include "MediaRepository.h"
#include "NextcloudController.h"

namespace {

QString absolute(const QString &folder)
{
    QString f = folder.trimmed();
    while (f.endsWith(QLatin1Char('/'))) {
        f.chop(1);
    }
    return f.startsWith(QLatin1Char('/')) ? f : QLatin1Char('/') + f;
}

}

AlbumController::AlbumController(NextcloudController *nextcloud, QObject *parent)
    : QObject(parent)
    , m_nextcloud(nextcloud)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(2000);
    connect(&m_debounce, &QTimer::timeout, this, &AlbumController::runSync);
    m_periodic.setInterval(10 * 60 * 1000);
    connect(&m_periodic, &QTimer::timeout, this, &AlbumController::scheduleSync);
    m_periodic.start();
    if (m_nextcloud) {
        connect(m_nextcloud, &NextcloudController::stateChanged, this, [this] { scheduleSync(); });
        connect(m_nextcloud, &NextcloudController::cloudDataChanged, this, [this] { scheduleSync(); });
    }
    setState(m_nextcloud && m_nextcloud->account().isValid() ? SyncIdle : SyncNoAccount);
}

QString AlbumController::syncStatus() const
{
    switch (m_state) {
    case SyncNoAccount:
        return i18n("Albums are only stored on this computer (Nextcloud is not connected).");
    case SyncIdle:
        return i18n("Albums are in sync with Nextcloud.");
    case SyncRunning:
        return i18n("Synchronising albums …");
    case SyncOffline:
        return i18n("Nextcloud cannot be reached. Changes to albums are kept and sent later.");
    case SyncUnauthorized:
        return i18n("Nextcloud rejected the login. Please connect again in the settings.");
    case SyncError:
        return m_detail.isEmpty() ? i18n("Albums could not be synchronised.") : i18n("Albums could not be synchronised: %1", m_detail);
    }
    return {};
}

void AlbumController::setState(SyncState state, const QString &detail)
{
    m_state = state;
    m_detail = detail;
    Q_EMIT syncStateChanged();
}

void AlbumController::setCollectionsFolder(const QString &folder)
{
    if (folder != m_collections && !folder.trimmed().isEmpty()) {
        m_collections = folder;
        Q_EMIT folderSettingsChanged();
        scheduleSync();
    }
}

void AlbumController::setUploadsFolder(const QString &folder)
{
    if (folder != m_uploads && !folder.trimmed().isEmpty()) {
        m_uploads = folder;
        Q_EMIT folderSettingsChanged();
    }
}

qint64 AlbumController::createAlbum(const QString &name)
{
    if (KidsMode::active()) {
        return 0;
    }
    const qint64 id = AlbumRepository().create(name);
    if (id > 0) {
        Q_EMIT albumsChanged();
        scheduleSync();
    }
    return id;
}

void AlbumController::renameAlbum(qint64 albumId, const QString &name)
{
    if (KidsMode::active()) {
        return;
    }
    AlbumRepository().rename(albumId, name);
    Q_EMIT albumsChanged();
    scheduleSync();
}

void AlbumController::addToAlbum(qint64 albumId, const QList<qint64> &mediaIds)
{
    if (KidsMode::active()) {
        return;
    }
    MediaRepository media;
    QList<qint64> now, ask;
    for (const qint64 id : mediaIds) {
        if (const auto r = media.get(id)) {
            (AlbumUploader::isLocalOnly(*r) ? ask : now) << id;
        }
    }
    AlbumRepository albums;
    if (!now.isEmpty()) {
        albums.addMedia(albumId, now);
    }
    albums.setLastUsedAlbum(albumId);
    Q_EMIT albumsChanged();
    if (!ask.isEmpty()) {
        Q_EMIT localOnlyDecisionNeeded(albumId, ask);
    }
    scheduleSync();
}

void AlbumController::decideLocalOnly(qint64 albumId, const QList<qint64> &mediaIds, bool upload)
{
    if (KidsMode::active()) {
        return;
    }
    if (!upload) {
        AlbumRepository().addMedia(albumId, mediaIds);
        Q_EMIT albumsChanged();
        scheduleSync();
        return;
    }
    const auto dav = m_nextcloud ? m_nextcloud->makeClient() : nullptr;
    if (!dav) {
        Q_EMIT message(i18n("Nextcloud is not connected, so the pictures cannot be uploaded."));
        return;
    }
    auto *watcher = new QFutureWatcher<AlbumUploader::Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const auto r = watcher->result();
        watcher->deleteLater();
        if (r.failed > 0) {
            Q_EMIT message(i18np("%1 picture could not be uploaded: %2", "%1 pictures could not be uploaded: %2", r.failed, r.errors.value(0)));
        }
        Q_EMIT albumsChanged();
        Q_EMIT cloudDataChanged();
        scheduleSync();
    });
    const QString uploads = absolute(m_uploads);
    watcher->setFuture(QtConcurrent::run([this, albumId, mediaIds, uploads] {
        const auto client = m_nextcloud->makeClient();
        AlbumRepository albums;
        MediaRepository media;
        if (!client) {
            return AlbumUploader::Result{0, 0, int(mediaIds.size()), {i18n("Not connected")}};
        }
        return AlbumUploader(*client, albums, media, uploads).add(albumId, mediaIds, AlbumUploader::Decision::Upload);
    }));
}

void AlbumController::removeFromAlbum(qint64 albumId, const QList<qint64> &mediaIds)
{
    if (KidsMode::active()) {
        return;
    }
    AlbumRepository().removeMedia(albumId, mediaIds);
    Q_EMIT albumsChanged();
    scheduleSync();
}

void AlbumController::deleteAlbum(qint64 albumId, bool alsoFiles)
{
    if (KidsMode::active()) {
        return;
    }
    const QList<qint64> members = AlbumRepository().deleteAlbum(albumId);
    Q_EMIT albumsChanged();
    scheduleSync();
    if (alsoFiles && !members.isEmpty()) {
        Q_EMIT deleteFilesRequested(members);
    }
}

int AlbumController::unavailableCount(qint64 albumId) const
{
    int n = 0;
    for (const AlbumItemInfo &i : AlbumRepository().items(albumId)) {
        n += !i.available();
    }
    return n;
}

QStringList AlbumController::unavailableNames(qint64 albumId) const
{
    QStringList out;
    for (const AlbumItemInfo &i : AlbumRepository().items(albumId)) {
        if (!i.available()) {
            out << i.name;
        }
    }
    return out;
}

QString AlbumController::albumName(qint64 albumId) const
{
    const auto a = AlbumRepository().get(albumId);
    return a ? a->name : QString();
}

QStringList AlbumController::albumModelNames() const
{
    QStringList out;
    for (const Album &a : AlbumRepository().albums()) {
        out << a.name;
    }
    return out;
}

QList<qint64> AlbumController::albumIds() const
{
    QList<qint64> out;
    for (const Album &a : AlbumRepository().albums()) {
        out << a.id;
    }
    return out;
}

void AlbumController::exportToFolder(qint64 albumId, const QString &targetDir)
{
    runExport(albumId, targetDir, false);
}

void AlbumController::exportToZip(qint64 albumId, const QString &zipPath)
{
    runExport(albumId, zipPath, true);
}

void AlbumController::runExport(qint64 albumId, const QString &target, bool zip)
{
    if (m_exporting) {
        Q_EMIT message(i18n("An export is already running."));
        return;
    }
    m_exporting = true;
    m_cancelExport = false;
    Q_EMIT exportingChanged();
    auto *watcher = new QFutureWatcher<AlbumExporter::Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const auto r = watcher->result();
        watcher->deleteLater();
        m_exporting = false;
        Q_EMIT exportingChanged();
        if (r.cancelled) {
            Q_EMIT exportFinished(false, i18n("The export was cancelled."));
        } else if (!r.error.isEmpty() || (r.exported == 0 && r.path.isEmpty())) {
            Q_EMIT exportFinished(false, r.error.isEmpty() ? i18n("Nothing to export.") : r.error);
        } else {
            QString text = i18np("Exported %1 picture to %2", "Exported %1 pictures to %2", r.exported, r.path);
            if (r.skipped + r.failed > 0) {
                text += QLatin1Char(' ') + i18n("(%1 not available or failed)", r.skipped + r.failed);
            }
            Q_EMIT exportFinished(true, text);
        }
    });
    NextcloudController *nextcloud = m_nextcloud;
    watcher->setFuture(QtConcurrent::run([this, albumId, target, zip, nextcloud] {
        AlbumRepository albums;
        // cloud pictures are fetched through the account's client; the cache lives under the system temp directory
        std::unique_ptr<CloudThumbnails> cloud;
        if (nextcloud && nextcloud->account().isValid()) {
            cloud = std::make_unique<CloudThumbnails>(QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/galgal-export"),
                                                       QString(), [nextcloud] { return nextcloud->makeClient(); });
        }
        AlbumExporter exporter(albums, cloud.get());
        const auto progress = [this](int done, int total) {
            QMetaObject::invokeMethod(this, [this, done, total] { Q_EMIT exportProgress(done, total); }, Qt::QueuedConnection);
            return !m_cancelExport.load();
        };
        return zip ? exporter.toZip(albumId, target, progress) : exporter.toFolder(albumId, target, progress);
    }));
}

void AlbumController::syncNow()
{
    m_debounce.stop();
    runSync();
}

void AlbumController::scheduleSync()
{
    if (m_nextcloud && m_nextcloud->account().isValid()) {
        m_debounce.start();
    } else if (m_state != SyncNoAccount) {
        setState(SyncNoAccount);
    }
}

void AlbumController::runSync()
{
    if (!m_nextcloud || !m_nextcloud->account().isValid()) {
        setState(SyncNoAccount);
        Q_EMIT syncFinished();
        return;
    }
    if (m_running) {
        m_again = true;
        return;
    }
    m_running = true;
    setState(SyncRunning);
    auto *watcher = new QFutureWatcher<CollectionSync::Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const auto r = watcher->result();
        watcher->deleteLater();
        m_running = false;
        if (r.offline) {
            setState(SyncOffline);
        } else if (r.unauthorized) {
            setState(SyncUnauthorized);
        } else if (!r.error.isEmpty()) {
            setState(SyncError, r.error);
        } else {
            setState(SyncIdle);
        }
        if (r.pulled + r.deleted + r.merged > 0) {
            Q_EMIT albumsChanged();
        }
        Q_EMIT syncFinished();
        if (m_again) {
            m_again = false;
            scheduleSync();
        }
    });
    const QString folder = absolute(m_collections);
    watcher->setFuture(QtConcurrent::run([this, folder] {
        const auto client = m_nextcloud->makeClient();
        if (!client) {
            CollectionSync::Result r;
            r.error = i18n("Not connected");
            return r;
        }
        AlbumRepository albums;
        return CollectionSync(*client, albums, folder, AlbumRepository::defaultDevice()).syncAll();
    }));
}
