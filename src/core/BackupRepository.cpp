#include "BackupRepository.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include "Database.h"

namespace {
QSqlQuery prepared(const QString &sql, const QVariantList &binds = {})
{
    QSqlQuery q(Database::connection());
    q.prepare(sql);
    for (const QVariant &b : binds) {
        q.addBindValue(b);
    }
    return q;
}

BackupPair fromQuery(const QSqlQuery &q)
{
    BackupPair p;
    p.id = q.value(0).toLongLong();
    p.localPath = q.value(1).toString();
    p.remotePath = q.value(2).toString();
    p.includeSub = q.value(3).toBool();
    p.unmeteredOnly = q.value(4).toBool();
    p.skipHidden = q.value(5).toBool();
    p.excludedExt = q.value(6).toString();
    p.lastSyncMs = q.value(7).toLongLong();
    return p;
}

const QString kPairColumns = QStringLiteral("id, local_path, remote_path, include_sub, unmetered_only, skip_hidden, excluded_ext, last_sync_ms");
}

qint64 BackupRepository::addPair(const BackupPair &p)
{
    QSqlQuery q = prepared(QStringLiteral("INSERT INTO backup_pairs(local_path, remote_path, include_sub, unmetered_only, skip_hidden, excluded_ext)"
                                          " VALUES (?, ?, ?, ?, ?, ?)"),
                           {p.localPath, p.remotePath, p.includeSub ? 1 : 0, p.unmeteredOnly ? 1 : 0, p.skipHidden ? 1 : 0, QString(p.excludedExt.isNull() ? QStringLiteral("") : p.excludedExt)});
    return q.exec() ? q.lastInsertId().toLongLong() : 0;
}

void BackupRepository::updatePair(const BackupPair &p)
{
    prepared(QStringLiteral("UPDATE backup_pairs SET local_path = ?, remote_path = ?, include_sub = ?, unmetered_only = ?, skip_hidden = ?, excluded_ext = ? WHERE id = ?"),
             {p.localPath, p.remotePath, p.includeSub ? 1 : 0, p.unmeteredOnly ? 1 : 0, p.skipHidden ? 1 : 0, QString(p.excludedExt.isNull() ? QStringLiteral("") : p.excludedExt), p.id})
        .exec();
}

void BackupRepository::removePair(qint64 id)
{
    prepared(QStringLiteral("DELETE FROM backup_pairs WHERE id = ?"), {id}).exec();
}

QList<BackupPair> BackupRepository::pairs() const
{
    QList<BackupPair> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM backup_pairs ORDER BY id").arg(kPairColumns));
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    }
    return out;
}

std::optional<BackupPair> BackupRepository::pair(qint64 id) const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM backup_pairs WHERE id = ?").arg(kPairColumns), {id});
    if (q.exec() && q.next()) {
        return fromQuery(q);
    }
    return std::nullopt;
}

void BackupRepository::setLastSync(qint64 id, qint64 ms)
{
    prepared(QStringLiteral("UPDATE backup_pairs SET last_sync_ms = ? WHERE id = ?"), {ms, id}).exec();
}

std::optional<BackupFileState> BackupRepository::fileState(qint64 pairId, const QString &relPath) const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT mtime_ms, size, remote_path FROM backup_files WHERE pair_id = ? AND rel_path = ?"), {pairId, relPath});
    if (q.exec() && q.next()) {
        return BackupFileState{q.value(0).toLongLong(), q.value(1).toLongLong(), q.value(2).toString()};
    }
    return std::nullopt;
}

void BackupRepository::recordFile(qint64 pairId, const QString &relPath, qint64 mtimeMs, qint64 size, const QString &remotePath)
{
    QSqlQuery q = prepared(QStringLiteral("INSERT INTO backup_files(pair_id, rel_path, mtime_ms, size, remote_path) VALUES (?, ?, ?, ?, ?)"
                                          " ON CONFLICT(pair_id, rel_path) DO UPDATE SET mtime_ms = excluded.mtime_ms, size = excluded.size, remote_path = excluded.remote_path"),
                           {pairId, relPath, mtimeMs, size, remotePath});
    if (!q.exec()) {
        qWarning("recordFile failed: %s", qPrintable(q.lastError().text()));
    }
}

std::optional<QString> BackupRepository::uploadByHash(const QString &sha256) const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT remote_path FROM backup_uploads WHERE hash = ?"), {sha256});
    if (q.exec() && q.next()) {
        return q.value(0).toString();
    }
    return std::nullopt;
}

void BackupRepository::recordUpload(const QString &sha256, const QString &remotePath)
{
    prepared(QStringLiteral("INSERT OR REPLACE INTO backup_uploads(hash, remote_path, uploaded_ms) VALUES (?, ?, ?)"),
             {sha256, remotePath, QDateTime::currentMSecsSinceEpoch()})
        .exec();
}

void BackupRepository::log(qint64 pairId, const QString &file, const QString &remotePath, bool ok, const QString &message)
{
    prepared(QStringLiteral("INSERT INTO backup_log(ts_ms, pair_id, file, remote_path, ok, message) VALUES (?, ?, ?, ?, ?, ?)"),
             {QDateTime::currentMSecsSinceEpoch(), pairId, file, remotePath, ok ? 1 : 0, message})
        .exec();
}

QList<BackupLogEntry> BackupRepository::logEntries(int limit) const
{
    QList<BackupLogEntry> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT id, ts_ms, pair_id, file, remote_path, ok, message FROM backup_log ORDER BY id DESC LIMIT ?"), {limit});
    if (q.exec()) {
        while (q.next()) {
            out.append({q.value(0).toLongLong(), q.value(1).toLongLong(), q.value(2).toLongLong(), q.value(3).toString(), q.value(4).toString(),
                        q.value(6).toString(), q.value(5).toBool()});
        }
    }
    return out;
}

void BackupRepository::prune(int maxEntries)
{
    prepared(QStringLiteral("DELETE FROM backup_log WHERE id NOT IN (SELECT id FROM backup_log ORDER BY id DESC LIMIT ?)"), {maxEntries}).exec();
}
