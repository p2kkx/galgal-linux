#pragma once

#include <QObject>
#include <QUrl>

class NextcloudController;

// Where a video plays from: the local file, or for pictures only in Nextcloud an address on the loopback proxy that adds the
// login (the player never sees credentials).
class VideoController : public QObject
{
    Q_OBJECT
public:
    static constexpr int kSeekStepMs = 5000;

    explicit VideoController(NextcloudController *nextcloud, QObject *parent = nullptr);

    // Empty URL (and a message) if the video cannot be played: unknown row, cloud video without an account.
    Q_INVOKABLE QUrl sourceFor(qint64 mediaId);
    // New position after seeking by `deltaMs`, kept inside 0…duration (an unknown duration of 0 stays at the start).
    Q_INVOKABLE static qint64 clampSeek(qint64 positionMs, qint64 deltaMs, qint64 durationMs);

Q_SIGNALS:
    void message(const QString &text);

private:
    NextcloudController *m_nextcloud;
};
