#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <atomic>

#include "AnalysisExport.h"
#include "AnalysisLock.h"
#include "ServiceUnits.h"

// QML bridge for the analysis: runs it in the window (one at a time, also across processes), reports the state of the
// models and of the background service, renames/merges people and writes results into files on request.
class AnalysisController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(int progressDone READ progressDone NOTIFY progressChanged)
    Q_PROPERTY(int progressTotal READ progressTotal NOTIFY progressChanged)
    Q_PROPERTY(QStringList missingModels READ missingModels NOTIFY statusChanged)
    Q_PROPERTY(QString modelDir READ modelDir NOTIFY statusChanged)
    Q_PROPERTY(bool facesAvailable READ facesAvailable NOTIFY statusChanged)
    Q_PROPERTY(bool tagsAvailable READ tagsAvailable NOTIFY statusChanged)
    Q_PROPERTY(bool ocrAvailable READ ocrAvailable NOTIFY statusChanged)
    Q_PROPERTY(bool serviceInstalled READ serviceInstalled NOTIFY statusChanged)
    Q_PROPERTY(bool serviceEnabled READ serviceEnabled NOTIFY statusChanged)
    Q_PROPERTY(QString serviceLastResult READ serviceLastResult NOTIFY statusChanged)
    Q_PROPERTY(QString serviceLastRun READ serviceLastRun NOTIFY statusChanged)

public:
    explicit AnalysisController(const QString &dataDir, QObject *parent = nullptr);
    ~AnalysisController() override;

    bool running() const { return m_running; }
    int progressDone() const { return m_done; }
    int progressTotal() const { return m_total; }
    QStringList missingModels() const { return m_missing; }
    QString modelDir() const;
    bool facesAvailable() const { return m_faces; }
    bool tagsAvailable() const { return m_tags; }
    bool ocrAvailable() const { return m_ocr; }
    bool serviceInstalled() const { return m_service.installed; }
    bool serviceEnabled() const { return m_service.enabled; }
    QString serviceLastResult() const { return m_service.lastResult; }
    QString serviceLastRun() const { return m_service.lastRunText; }

    // tests / main
    void setModelDir(const QString &dir);
    void setUnitDir(const QString &dir) { m_unitDir = dir; }
    void setExePath(const QString &path) { m_exe = path; }
    void setServiceRunner(ServiceUnits::Runner runner) { m_runner = std::move(runner); }
    Q_INVOKABLE void setRunOptions(bool faces, bool tags, bool ocr, bool largeModel, bool onlyOnAc, bool onlyUnmetered);

    Q_INVOKABLE void refresh(); // models and service state
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool setServiceEnabled(bool on, int intervalMinutes = 60);
    // false for an empty name; a name that another person has asks first (mergeRequested) and changes nothing
    Q_INVOKABLE bool renamePerson(qint64 personId, const QString &name);
    Q_INVOKABLE void mergePersons(qint64 from, qint64 into);
    Q_INVOKABLE void writeMetadataNow(bool tags, bool faces);
    // {people: [names or "Unknown #n" labels], text: recognised text} for the details panel
    Q_INVOKABLE QVariantMap detailsOf(qint64 mediaId) const;

Q_SIGNALS:
    void runningChanged();
    void progressChanged();
    void statusChanged();
    void personsChanged();
    void mergeRequested(qint64 personId, qint64 otherId, const QString &name);
    // "done" (with counts), "busy" (another analysis is running), "unavailable" (no step can run), "cancelled"
    void runFinished(const QString &outcome, int processed, int skipped, int failed);
    void writeFinished(int written, int skipped, int failed);

private:
    struct RunResult {
        QString outcome;
        int processed = 0, skipped = 0, failed = 0;
    };
    RunResult runAnalysis();
    void setProgress(int done, int total);
    void reindexPerson(qint64 personId) const;

    QString m_dataDir, m_modelDir, m_unitDir, m_exe;
    ServiceUnits::Runner m_runner;
    ServiceUnits::Status m_service;
    QStringList m_missing;
    bool m_faces = false, m_tags = false, m_ocr = false;
    bool m_optFaces = true, m_optTags = true, m_optOcr = false, m_optLarge = false, m_onlyAc = true, m_onlyUnmetered = true;
    bool m_running = false;
    int m_done = 0, m_total = 0;
    std::atomic_bool m_cancel{false};
    QFutureWatcher<RunResult> m_runWatcher;
    QFutureWatcher<AnalysisExport::Counts> m_writeWatcher;
};
