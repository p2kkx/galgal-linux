#pragma once

#include <QtGlobal>

// Which analysis step has run for which version of a file (its modification time). A changed file makes every step due again.
class AnalysisState
{
public:
    enum Step { Faces, Classify, Ocr, Gps };

    bool isDue(qint64 mediaId, qint64 mtimeMs, Step step) const;
    void markDone(qint64 mediaId, qint64 mtimeMs, Step step, qint64 nowMs);
    void reset(qint64 mediaId);
};
