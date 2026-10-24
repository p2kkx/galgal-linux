#include "AnalysisLog.h"

#include <QDateTime>
#include <QSqlQuery>
#include <QVariant>

#include "Database.h"

void AnalysisLog::add(const QString &message, qint64 mediaId)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("INSERT INTO analysis_log(ts_ms, message, media_id) VALUES (?, ?, ?)"));
    q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    q.addBindValue(message);
    q.addBindValue(mediaId > 0 ? QVariant(mediaId) : QVariant());
    q.exec();
    static int sinceLastPrune = 0;
    if (++sinceLastPrune >= 200) {
        sinceLastPrune = 0;
        prune();
    }
}

QList<AnalysisLogEntry> AnalysisLog::entries(int limit) const
{
    QList<AnalysisLogEntry> out;
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT id, ts_ms, message, media_id FROM analysis_log ORDER BY id DESC LIMIT ?"));
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) {
            out.append({q.value(0).toLongLong(), q.value(1).toLongLong(), q.value(3).toLongLong(), q.value(2).toString()});
        }
    }
    return out;
}

void AnalysisLog::prune(int maxEntries)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("DELETE FROM analysis_log WHERE id NOT IN (SELECT id FROM analysis_log ORDER BY id DESC LIMIT ?)"));
    q.addBindValue(maxEntries);
    q.exec();
}
