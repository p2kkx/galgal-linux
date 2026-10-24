#pragma once

#include <QDate>
#include <QList>
#include <QString>
#include <optional>

#include "MediaRepository.h"

struct SearchQuery {
    QString text;
    bool useName = true, useTags = true, usePeople = true, useOcr = true;
    std::optional<QDate> from, to; // whole days, both inclusive, on the smart date
    SortMode sort = SortMode::Smart;
};

// FTS5 index (table search_fts) over names, tags (manual, and automatic ones from `minTagConfidence` on), people and
// recognised text. Whoever changes one of these calls reindexMedia(); syncMissing() repairs everything else.
class SearchIndex
{
public:
    explicit SearchIndex(double minTagConfidence = 0.5)
        : m_minConfidence(minTagConfidence)
    {
    }

    void reindexMedia(qint64 mediaId);
    void reindexAll();   // from scratch
    void syncMissing();  // indexes rows that have no entry, drops entries of rows that are gone
    void remove(qint64 mediaId);

    // The MATCH expression for `query` (words quoted, the last one a prefix); empty = nothing can match.
    static QString matchExpression(const SearchQuery &query);
    // Filter for the grid: same restriction as search().
    static MediaFilter filterFor(const SearchQuery &query);
    QList<qint64> search(const SearchQuery &query) const;

private:
    double m_minConfidence;
};
