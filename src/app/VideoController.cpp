#include "KidsMode.h"
#include "VideoController.h"

#include <KLocalizedString>

#include <QFutureWatcher>
#include <QtConcurrent>

#include "CloudVideoProxy.h"
#include "VideoExporter.h"
#include "MediaRepository.h"
#include "NextcloudController.h"

VideoController::VideoController(NextcloudController *nextcloud, QObject *parent)
    : QObject(parent)
    , m_nextcloud(nextcloud)
{
}

qint64 VideoController::clampSeek(qint64 positionMs, qint64 deltaMs, qint64 durationMs)
{
    const qint64 target = positionMs + deltaMs;
    return qBound<qint64>(0, target, qMax<qint64>(0, durationMs));
}

void VideoController::startExport(qint64 mediaId, qint64 startMs, qint64 endMs, const QRectF &cropFraction, bool replaceOriginal)
{
    if (KidsMode::active()) {
        return;
    }
    const auto row = MediaRepository().get(mediaId);
    if (!row) {
        Q_EMIT exportFinished(false, i18n("The video is no longer in the library."));
        return;
    }
    if (row->source == 1) {
        Q_EMIT exportFinished(false, i18n("This video is only in Nextcloud. Save it locally first, then edit it."));
        return;
    }
    if (m_exporting) {
        Q_EMIT exportFinished(false, i18n("An export is already running."));
        return;
    }
    m_exporting = true;
    m_cancel = false;
    Q_EMIT exportingChanged();
    auto *watcher = new QFutureWatcher<VideoExportResult>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const VideoExportResult r = watcher->result();
        watcher->deleteLater();
        m_exporting = false;
        Q_EMIT exportingChanged();
        if (r.ok) {
            Q_EMIT newFileCreated(r.path);
            Q_EMIT exportFinished(true, r.path);
        } else {
            Q_EMIT exportFinished(false, r.error);
        }
    });
    const QString path = row->path;
    watcher->setFuture(QtConcurrent::run([this, path, startMs, endMs, cropFraction, replaceOriginal] {
        VideoEdit edit;
        edit.startMs = startMs;
        edit.endMs = endMs;
        edit.cropFraction = cropFraction;
        return exportVideo(path, edit, replaceOriginal ? SaveMode::ReplaceOriginal : SaveMode::SaveCopy, [this](double fraction) {
            QMetaObject::invokeMethod(this, [this, fraction] { Q_EMIT exportProgress(fraction); }, Qt::QueuedConnection);
            return !m_cancel.load();
        });
    }));
}

QUrl VideoController::sourceFor(qint64 mediaId)
{
    const auto row = MediaRepository().get(mediaId);
    if (!row) {
        return {};
    }
    if (row->source != 1) {
        return QUrl::fromLocalFile(row->path);
    }
    if (!m_nextcloud || !m_nextcloud->account().isValid()) {
        Q_EMIT message(i18n("This video is in Nextcloud. Connect your account in the settings to play it."));
        return {};
    }
    const QUrl url = m_nextcloud->videoProxy()->urlFor(row->remotePath);
    if (!url.isValid()) {
        Q_EMIT message(i18n("The video cannot be streamed right now."));
    }
    return url;
}
