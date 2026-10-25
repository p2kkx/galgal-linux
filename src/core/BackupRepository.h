#pragma once

#include <QList>
#include <QString>
#include <optional>

struct BackupPair {
    qint64 id = 0;
    QString localPath, remotePath;
    bool includeSub = true, unmeteredOnly = true, skipHidden = true;
    QString excludedExt; // ';'-separated, with or without dot, case ignored
    qint64 lastSyncMs = 0;
};

struct BackupFileState {
    qint64 mtimeMs = 0, size = 0;
    QString remotePath;
};

struct BackupLogEntry {
    qint64 id = 0, tsMs = 0, pairId = 0;
    QString file, remotePath, message;
    bool ok = false;
};

class BackupRepository
{
public:
    static constexpr int kMaxLog = 5000;

    qint64 addPair(const BackupPair &pair);
    void updatePair(const BackupPair &pair);
    void removePair(qint64 id); // its file records go with it; uploaded content hashes stay (the files are on the server)
    QList<BackupPair> pairs() const;
    std::optional<BackupPair> pair(qint64 id) const;
    void setLastSync(qint64 id, qint64 ms);

    std::optional<BackupFileState> fileState(qint64 pairId, const QString &relPath) const;
    void recordFile(qint64 pairId, const QString &relPath, qint64 mtimeMs, qint64 size, const QString &remotePath);
    std::optional<QString> uploadByHash(const QString &sha256) const;
    void recordUpload(const QString &sha256, const QString &remotePath);

    void log(qint64 pairId, const QString &file, const QString &remotePath, bool ok, const QString &message);
    QList<BackupLogEntry> logEntries(int limit = 200) const; // newest first
    void prune(int maxEntries = kMaxLog);
};
