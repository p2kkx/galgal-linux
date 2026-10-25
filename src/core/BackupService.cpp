#include "BackupService.h"

#include <QDir>
#include <QFileInfo>

#include "BackupRepository.h"
#include "BackupRunner.h"
#include "CloudLinker.h"
#include "MediaRepository.h"

int BackupService::exitCodeFor(const Summary &s)
{
    if (s.pairs == 0 || (s.paused && s.uploaded == 0 && s.skipped == 0 && s.failed == 0)) {
        return kExitNothingToDo;
    }
    if (s.offline || s.unauthorized) {
        return kExitUnavailable;
    }
    return s.failed > 0 ? kExitSomeFailed : kExitOk;
}

BackupService::Summary BackupService::runAll(const std::function<std::unique_ptr<WebDavClient>()> &clientFactory, const AnalysisConditions &conditions,
                                             std::atomic_bool *cancel)
{
    Summary total;
    BackupRunner runner(clientFactory, conditions);
    for (const BackupPair &pair : BackupRepository().pairs()) {
        if (cancel && cancel->load()) {
            total.cancelled = true;
            break;
        }
        ++total.pairs;
        const auto s = runner.runPair(pair, cancel);
        total.uploaded += s.uploaded;
        total.skipped += s.skipped;
        total.failed += s.failed;
        total.paused = total.paused || s.paused;
        total.cancelled = total.cancelled || s.cancelled;
        if (s.offline || s.unauthorized) {
            total.offline = total.offline || s.offline;
            total.unauthorized = total.unauthorized || s.unauthorized;
            break; // the other pairs would fail the same way
        }
    }
    return total;
}

int BackupService::linkUploaded()
{
    int linked = 0;
    MediaRepository media;
    BackupRepository repo;
    for (const BackupPair &pair : repo.pairs()) {
        const QDir base(pair.localPath);
        const QHash<QString, MediaRecord> rows = media.byFolderPrefix(pair.localPath);
        for (const MediaRecord &r : rows) {
            if (r.source == 2 || r.source == 1) {
                continue;
            }
            const auto state = repo.fileState(pair.id, base.relativeFilePath(r.path));
            if (!state || state->mtimeMs != r.mtimeMs || state->size != r.size) {
                continue; // not uploaded by a pair, or changed since
            }
            CloudLinker::linkTo(r.id, state->remotePath);
            ++linked;
        }
    }
    return linked;
}
