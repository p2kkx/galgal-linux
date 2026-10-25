#include "KidsMode.h"
#include "AnalysisController.h"

#include <QCoreApplication>
#include <QNetworkInformation>
#include <QtConcurrent>

#include <KLocalizedString>

#include "AnalysisPipeline.h"
#include "AnalysisState.h"
#include "FaceRepository.h"
#include "ModelLocator.h"
#include "OpenCvSteps.h"
#include "PowerState.h"
#include "SearchIndex.h"
#include "TesseractOcr.h"

AnalysisController::AnalysisController(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_unitDir(ServiceUnits::defaultUnitDir())
    , m_exe(QCoreApplication::applicationFilePath())
    , m_runner(ServiceUnits::systemctlRunner())
{
    connect(&m_runWatcher, &QFutureWatcher<RunResult>::finished, this, [this] {
        const RunResult r = m_runWatcher.result();
        m_running = false;
        Q_EMIT runningChanged();
        setProgress(0, 0);
        Q_EMIT runFinished(r.outcome, r.processed, r.skipped, r.failed);
        Q_EMIT personsChanged();
    });
    connect(&m_writeWatcher, &QFutureWatcher<AnalysisExport::Counts>::finished, this, [this] {
        const auto c = m_writeWatcher.result();
        Q_EMIT writeFinished(c.written, c.skipped, c.failed);
    });
    refresh();
}

AnalysisController::~AnalysisController()
{
    m_cancel = true;
    m_runWatcher.waitForFinished();
    m_writeWatcher.waitForFinished();
}

QString AnalysisController::modelDir() const
{
    return m_modelDir.isEmpty() ? ModelLocator().dir() : m_modelDir;
}

void AnalysisController::setModelDir(const QString &dir)
{
    m_modelDir = dir;
    refresh();
}

void AnalysisController::setRunOptions(bool faces, bool tags, bool ocr, bool largeModel, bool onlyOnAc, bool onlyUnmetered)
{
    m_optFaces = faces;
    m_optTags = tags;
    m_optOcr = ocr;
    m_optLarge = largeModel;
    m_onlyAc = onlyOnAc;
    m_onlyUnmetered = onlyUnmetered;
}

void AnalysisController::refresh()
{
    const ModelLocator models(m_modelDir);
    m_missing = models.missing();
    m_faces = createFaceDetector(models) && createFaceEmbedder(models);
    m_tags = bool(createImageClassifier(models, m_optLarge));
    m_ocr = bool(createOcrEngine());
    m_service = ServiceUnits::status(m_unitDir, m_runner);
    Q_EMIT statusChanged();
}

void AnalysisController::setProgress(int done, int total)
{
    m_done = done;
    m_total = total;
    Q_EMIT progressChanged();
}

void AnalysisController::start()
{
    if (KidsMode::active()) {
        return;
    }
    if (m_running) {
        return;
    }
    m_running = true;
    m_cancel = false;
    Q_EMIT runningChanged();
    setProgress(0, 0);
    m_runWatcher.setFuture(QtConcurrent::run([this] { return runAnalysis(); }));
}

void AnalysisController::stop()
{
    m_cancel = true;
}

AnalysisController::RunResult AnalysisController::runAnalysis()
{
    RunResult result;
    auto lock = AnalysisLock::tryAcquire(m_dataDir);
    if (!lock) {
        result.outcome = QStringLiteral("busy");
        return result;
    }
    const ModelLocator models(m_modelDir);
    std::unique_ptr<FaceDetector> detector;
    std::unique_ptr<FaceEmbedder> embedder;
    std::unique_ptr<ImageClassifier> classifier;
    std::unique_ptr<OcrEngine> ocr;
    if (m_optFaces) {
        detector = createFaceDetector(models);
        embedder = createFaceEmbedder(models);
    }
    if (m_optTags) {
        classifier = createImageClassifier(models, m_optLarge);
    }
    if (m_optOcr) {
        ocr = createOcrEngine();
    }
    if (!((detector && embedder) || classifier || ocr)) {
        result.outcome = QStringLiteral("unavailable");
        return result;
    }
    AnalysisOptions options;
    options.faces = m_optFaces;
    options.tags = m_optTags;
    options.ocr = m_optOcr;
    options.classifierModel = m_optLarge ? QStringLiteral("efficientnet-lite2") : QStringLiteral("efficientnet-lite0");
    AnalysisConditions conditions;
    conditions.onlyOnAc = m_onlyAc;
    conditions.onlyUnmetered = m_onlyUnmetered;
    conditions.onAcPower = [] { return PowerState::onAcPower(); };
    conditions.unmetered = [] {
        if (!QNetworkInformation::loadDefaultBackend()) {
            return true;
        }
        return QNetworkInformation::instance()->isMetered() == false;
    };
    AnalysisPipeline pipeline({detector.get(), embedder.get(), classifier.get(), ocr.get()}, options, conditions, nullptr);
    connect(&pipeline, &AnalysisPipeline::progress, this, [this](int done, int total) { setProgress(done, total); }, Qt::QueuedConnection);
    const auto stats = pipeline.runOnce(&m_cancel);
    result.outcome = m_cancel ? QStringLiteral("cancelled") : QStringLiteral("done");
    result.processed = stats.processed;
    result.skipped = stats.skipped;
    result.failed = stats.failed;
    return result;
}

bool AnalysisController::setServiceEnabled(bool on, int intervalMinutes)
{
    bool ok = true;
    if (on) {
        ok = ServiceUnits::install(m_unitDir, {m_exe, intervalMinutes}) && ServiceUnits::enable(m_runner);
    } else {
        ServiceUnits::disable(m_runner);
        ok = ServiceUnits::remove(m_unitDir);
    }
    refresh();
    return ok;
}

bool AnalysisController::renamePerson(qint64 personId, const QString &name)
{
    if (KidsMode::active()) {
        return false;
    }
    FaceRepository repo;
    const auto r = repo.rename(personId, name);
    switch (r.kind) {
    case FaceRepository::RenameResult::Renamed:
        reindexPerson(personId);
        Q_EMIT personsChanged();
        return true;
    case FaceRepository::RenameResult::WouldMerge:
        Q_EMIT mergeRequested(personId, r.otherId, name.trimmed());
        return true;
    case FaceRepository::RenameResult::Invalid:
        break;
    }
    return false;
}

void AnalysisController::mergePersons(qint64 from, qint64 into)
{
    if (KidsMode::active()) {
        return;
    }
    const QList<qint64> media = FaceRepository().mediaOfPerson(from);
    FaceRepository().merge(from, into);
    SearchIndex index;
    for (const qint64 id : media) {
        index.reindexMedia(id);
    }
    Q_EMIT personsChanged();
}

void AnalysisController::writeMetadataNow(bool tags, bool faces)
{
    if (KidsMode::active()) {
        return;
    }
    if (m_writeWatcher.isRunning()) {
        return;
    }
    m_writeWatcher.setFuture(QtConcurrent::run([tags, faces] { return AnalysisExport::writeNow(tags, faces); }));
}

QVariantMap AnalysisController::detailsOf(qint64 mediaId) const
{
    FaceRepository repo;
    QStringList people;
    QList<qint64> seen;
    for (const FaceRecord &f : repo.facesOf(mediaId)) {
        if (f.personId <= 0 || seen.contains(f.personId)) {
            continue;
        }
        seen << f.personId;
        const auto p = repo.person(f.personId);
        people << (p && !p->name.isEmpty() ? p->name : i18n("Unknown person"));
    }
    return {{QStringLiteral("people"), people}, {QStringLiteral("text"), AnalysisState().ocrText(mediaId)}};
}

void AnalysisController::reindexPerson(qint64 personId) const
{
    SearchIndex index;
    for (const qint64 id : FaceRepository().mediaOfPerson(personId)) {
        index.reindexMedia(id);
    }
}
