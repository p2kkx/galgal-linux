#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QVariantList>
#include <atomic>
#include <functional>
#include <memory>

#include "AnalysisLock.h"
#include "ServiceUnits.h"
#include "WebDavClient.h"

// QML bridge for backup pairs: manage them, run them now, show the log, switch the background service.
class BackupController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool serviceInstalled READ serviceInstalled NOTIFY serviceChanged)
    Q_PROPERTY(bool serviceEnabled READ serviceEnabled NOTIFY serviceChanged)
    Q_PROPERTY(QString serviceLastResult READ serviceLastResult NOTIFY serviceChanged)
    Q_PROPERTY(QString serviceLastRun READ serviceLastRun NOTIFY serviceChanged)

public:
    using ClientFactory = std::function<std::unique_ptr<WebDavClient>()>;
    BackupController(const QString &dataDir, ClientFactory factory, QObject *parent = nullptr);
    ~BackupController() override;

    bool running() const { return m_running; }
    bool serviceInstalled() const { return m_service.installed; }
    bool serviceEnabled() const { return m_service.enabled; }
    QString serviceLastResult() const { return m_service.lastResult; }
    QString serviceLastRun() const { return m_service.lastRunText; }

    void setUnitDir(const QString &dir) { m_unitDir = dir; }
    void setExePath(const QString &path) { m_exe = path; }
    void setServiceRunner(ServiceUnits::Runner runner) { m_runner = std::move(runner); }

    // [{id, localPath, remotePath, includeSub, unmeteredOnly, skipHidden, excludedExt, lastSyncMs}]
    Q_INVOKABLE QVariantList pairs() const;
    // Empty string = done, otherwise the reason (local folder missing, remote folder empty or "/" or going upwards)
    Q_INVOKABLE QString addPair(const QString &localPath, const QString &remotePath, const QVariantMap &options);
    Q_INVOKABLE QString updatePair(qint64 id, const QString &localPath, const QString &remotePath, const QVariantMap &options);
    Q_INVOKABLE void removePair(qint64 id);
    Q_INVOKABLE QVariantList log(int limit = 200) const; // [{time (ms), file, remotePath, ok, message}]
    Q_INVOKABLE void runNow();
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool setServiceEnabled(bool on, int intervalMinutes);
    Q_INVOKABLE void refreshService();
    // Conditions of the window run (the service reads its own from the settings).
    Q_INVOKABLE void setConditions(bool onlyOnAc, bool onlyUnmetered);

Q_SIGNALS:
    void pairsChanged();
    void runningChanged();
    void serviceChanged();
    // outcome: "done", "busy" (another backup runs), "unauthorized" (no account or login rejected), "offline", "paused", "nothing" (no pairs), "cancelled"
    void runFinished(const QString &outcome, int uploaded, int skipped, int failed);
    void cloudDataChanged();

private:
    struct Result {
        QString outcome;
        int uploaded = 0, skipped = 0, failed = 0;
    };
    static QString normalisedRemote(const QString &remote, QString *error);
    QString applyPair(qint64 id, const QString &localPath, const QString &remotePath, const QVariantMap &options);

    QString m_dataDir, m_unitDir, m_exe;
    ClientFactory m_factory;
    ServiceUnits::Runner m_runner;
    ServiceUnits::Status m_service;
    bool m_running = false, m_onlyAc = true, m_onlyUnmetered = true;
    std::atomic_bool m_cancel{false};
    QFutureWatcher<Result> m_watcher;
};
