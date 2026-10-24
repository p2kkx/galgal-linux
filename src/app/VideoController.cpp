#include "VideoController.h"

#include <KLocalizedString>

#include "CloudVideoProxy.h"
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
