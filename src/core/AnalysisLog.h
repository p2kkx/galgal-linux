#pragma once

#include <QList>
#include <QString>

struct AnalysisLogEntry {
    qint64 id = 0, tsMs = 0, mediaId = 0;
    QString message;
};

// What the analysis did and where it failed; a click on an entry opens its picture (mediaId, 0 = none).
class AnalysisLog
{
public:
    static constexpr int kMaxEntries = 5000;

    void add(const QString &message, qint64 mediaId = 0); // keeps the log below kMaxEntries
    QList<AnalysisLogEntry> entries(int limit = 200) const; // newest first
    void prune(int maxEntries = kMaxEntries);
};
