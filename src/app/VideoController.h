#pragma once

#include <QObject>
#include <QRectF>
#include <atomic>
#include <QUrl>

class NextcloudController;

// Where a video plays from: the local file, or for pictures only in Nextcloud an address on the loopback proxy that adds the
// login (the player never sees credentials).
class VideoController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged)

public:
    static constexpr int kSeekStepMs = 5000;

    explicit VideoController(NextcloudController *nextcloud, QObject *parent = nullptr);

    // Empty URL (and a message) if the video cannot be played: unknown row, cloud video without an account.
    Q_INVOKABLE QUrl sourceFor(qint64 mediaId);
    // New position after seeking by `deltaMs`, kept inside 0…duration (an unknown duration of 0 stays at the start).
    bool exporting() const { return m_exporting; }
    // Exports a local video (trim in ms, crop as fractions of the picture) in the background; one export at a time.
    Q_INVOKABLE void startExport(qint64 mediaId, qint64 startMs, qint64 endMs, const QRectF &cropFraction, bool replaceOriginal);
    Q_INVOKABLE void cancelExport() { m_cancel = true; }
    Q_INVOKABLE static qint64 clampSeek(qint64 positionMs, qint64 deltaMs, qint64 durationMs);

Q_SIGNALS:
    void message(const QString &text);
    void exportingChanged();
    void exportProgress(double fraction);
    // ok: the written file; otherwise the reason. The index learns about a new file through newFileCreated.
    void exportFinished(bool ok, const QString &pathOrMessage);
    void newFileCreated(const QString &path);

private:
    NextcloudController *m_nextcloud;
    bool m_exporting = false;
    std::atomic_bool m_cancel{false};
};
