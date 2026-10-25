#pragma once

#include <atomic>
#include <functional>
#include <memory>

#include "AnalysisPipeline.h"
#include "WebDavClient.h"

// All backup pairs in one go (what the background service and "Back up now" run), plus linking of uploaded files
// with their local rows.
namespace BackupService {
// Exit codes of `galgal-linux --backup`: 0 done, 1 some files failed, 69 server unreachable or login rejected,
// 75 another backup is running, 78 nothing to do (no pairs, or conditions not met).
constexpr int kExitOk = 0, kExitSomeFailed = 1, kExitUnavailable = 69, kExitBusy = 75, kExitNothingToDo = 78;

struct Summary {
    int uploaded = 0, skipped = 0, failed = 0, pairs = 0;
    bool offline = false, unauthorized = false, paused = false, cancelled = false;
};
int exitCodeFor(const Summary &s);

Summary runAll(const std::function<std::unique_ptr<WebDavClient>()> &clientFactory, const AnalysisConditions &conditions, std::atomic_bool *cancel);

// Local rows of files that a pair uploaded become "local + cloud" (source 2) and absorb a cloud-only row of the upload.
// Only files recorded by a pair and unchanged since count. Returns how many rows were linked.
int linkUploaded();
}
