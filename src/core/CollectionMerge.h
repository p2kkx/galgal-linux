#pragma once

#include <QDateTime>
#include <QList>

#include "CollectionFile.h"

struct MergeContext {
    QDateTime now;                      // for the tombstone age
    QString device;                     // this device (unused by the rules, kept for callers that log)
    bool localChangedSinceLastSync = false;
    QDateTime lastSyncAt;
};

// Pure merge of two states of the same album (spec 4.2). Deterministic: the order of the output does not depend on which
// state is "local".
namespace CollectionMerge {
constexpr int kTombstoneDays = 90;

Collection merge(const Collection &local, const Collection &remote, const MergeContext &ctx);
// Two album files with the same id: the one with the later modifiedAt wins (a tie: the first); -1 for an empty list.
int newestIndex(const QList<Collection> &sameId);
}
