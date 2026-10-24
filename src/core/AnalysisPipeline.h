#pragma once

#include <QObject>
#include <atomic>
#include <functional>
#include <optional>

#include "AnalysisSteps.h"
#include "MediaRepository.h"

struct AnalysisOptions {
    bool faces = false, tags = false, ocr = false, cloudGps = false;
    QString classifierModel;        // stored as the app version of the automatic tags
    int maxTags = 5;
    double minTagConfidence = 0.1;
};

struct AnalysisConditions {
    std::function<bool()> onAcPower, unmetered;
    bool onlyOnAc = false, onlyUnmetered = false;
    // A missing probe counts as "yes": a machine that cannot tell is not held back.
    bool allowed() const
    {
        return !(onlyOnAc && onAcPower && !onAcPower()) && !(onlyUnmetered && unmetered && !unmetered());
    }
};

// Not owned; a null step is "not available" and never runs.
struct AnalysisSteps {
    FaceDetector *detector = nullptr;
    FaceEmbedder *embedder = nullptr;
    ImageClassifier *classifier = nullptr;
    OcrEngine *ocr = nullptr;
};

// Runs the enabled steps over every photo whose result is missing or older than the file. One bad picture is logged and
// never stops the run.
class AnalysisPipeline : public QObject
{
    Q_OBJECT
public:
    struct Stats {
        int processed = 0, skipped = 0, failed = 0;
    };
    // `localFileFor` hands out a readable local copy of a cloud-only row (nullopt: not reachable now, try again later).
    using FileProvider = std::function<std::optional<QString>(const MediaRecord &)>;

    AnalysisPipeline(AnalysisSteps steps, AnalysisOptions options, AnalysisConditions conditions, FileProvider localFileFor, QObject *parent = nullptr);

    // Stops between pictures when `cancel` becomes true or the conditions no longer hold (the rest counts as skipped).
    Stats runOnce(std::atomic_bool *cancel);

Q_SIGNALS:
    void progress(int done, int total);

private:
    AnalysisSteps m_steps;
    AnalysisOptions m_options;
    AnalysisConditions m_conditions;
    FileProvider m_fileFor;
};
