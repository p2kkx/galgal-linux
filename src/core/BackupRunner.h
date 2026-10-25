#pragma once

#include <QString>
#include <atomic>
#include <functional>
#include <memory>

#include "AnalysisPipeline.h"
#include "BackupRepository.h"
#include "WebDavClient.h"

// Uploads the files of one backup pair (local -> Nextcloud, never the other way, never deleting or overwriting anything).
// Unchanged files (path, mtime, size) are skipped, identical content is uploaded once across all pairs (SHA-256), a
// name that is taken on the server gets a counter ("x (2).jpg"). Offline or rejected logins end the run without
// marking anything as done, so the next run continues.
class BackupRunner
{
public:
    struct Stats {
        int uploaded = 0, skipped = 0, failed = 0;
        bool offline = false, unauthorized = false, paused = false, cancelled = false;
    };

    BackupRunner(std::function<std::unique_ptr<WebDavClient>()> clientFactory, AnalysisConditions conditions);

    Stats runPair(const BackupPair &pair, std::atomic_bool *cancel);
    // tests: called after a file was hashed and before it is uploaded
    void setAfterHashHook(std::function<void(const QString &path)> hook) { m_afterHash = std::move(hook); }
    // tests: called after the upload returned and before the file is checked for changes
    void setAfterUploadHook(std::function<void(const QString &path)> hook) { m_afterUpload = std::move(hook); }

private:
    std::function<std::unique_ptr<WebDavClient>()> m_factory;
    AnalysisConditions m_conditions;
    std::function<void(const QString &)> m_afterHash, m_afterUpload;
};
