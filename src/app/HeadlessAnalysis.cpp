#include "HeadlessAnalysis.h"

#include <QNetworkInformation>
#include <QTextStream>

#include "AnalysisLock.h"
#include "AnalysisPipeline.h"
#include "Database.h"
#include "ModelLocator.h"
#include "OpenCvSteps.h"
#include "PowerState.h"
#include "Settings.h"
#include "TesseractOcr.h"

int HeadlessAnalysis::run(const QString &dataDir)
{
    QTextStream out(stdout);
    auto lock = AnalysisLock::tryAcquire(dataDir);
    if (!lock) {
        out << "another analysis is running\n";
        return kExitBusy;
    }
    if (!Database::open(dataDir + QStringLiteral("/galgal.db"))) {
        out << "database cannot be opened\n";
        return kExitNoDatabase;
    }

    const ModelLocator models;
    std::unique_ptr<FaceDetector> detector;
    std::unique_ptr<FaceEmbedder> embedder;
    std::unique_ptr<ImageClassifier> classifier;
    std::unique_ptr<OcrEngine> ocr;
    if (Settings::mlFaces()) {
        detector = createFaceDetector(models);
        embedder = createFaceEmbedder(models);
    }
    if (Settings::mlTags()) {
        classifier = createImageClassifier(models, Settings::mlLargeModel());
    }
    if (Settings::mlOcr()) {
        ocr = createOcrEngine();
    }

    AnalysisOptions options;
    options.faces = Settings::mlFaces();
    options.tags = Settings::mlTags();
    options.ocr = Settings::mlOcr();
    options.cloudGps = false; // downloading needs the logged-in app: cloud pictures are handled by runs started from the window
    options.classifierModel = Settings::mlLargeModel() ? QStringLiteral("efficientnet-lite2") : QStringLiteral("efficientnet-lite0");

    AnalysisConditions conditions;
    conditions.onlyOnAc = Settings::analysisOnlyOnAc();
    conditions.onlyUnmetered = Settings::analysisOnlyUnmetered();
    conditions.onAcPower = [] { return PowerState::onAcPower(); };
    conditions.unmetered = [] {
        if (!QNetworkInformation::loadDefaultBackend()) {
            return true; // cannot tell: not held back
        }
        return QNetworkInformation::instance()->isMetered() == false;
    };

    AnalysisSteps steps{detector.get(), embedder.get(), classifier.get(), ocr.get()};
    const bool anything = (options.faces && detector && embedder) || (options.tags && classifier) || (options.ocr && ocr);
    if (!anything) {
        out << "no analysis step is available (models: " << models.dir() << ")\n";
        return kExitNothingAvailable;
    }

    AnalysisPipeline pipeline(steps, options, conditions, nullptr);
    const auto stats = pipeline.runOnce(nullptr);
    out << "analysed " << stats.processed << ", skipped " << stats.skipped << ", failed " << stats.failed << "\n";
    return stats.failed > 0 ? kExitSomeFailed : kExitOk;
}
