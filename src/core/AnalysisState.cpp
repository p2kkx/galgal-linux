#include "AnalysisState.h"

#include <QSqlQuery>
#include <QVariant>

#include "Database.h"

namespace {
const char *column(AnalysisState::Step s)
{
    switch (s) {
    case AnalysisState::Faces:
        return "faces_ms";
    case AnalysisState::Classify:
        return "classify_ms";
    case AnalysisState::Ocr:
        return "ocr_ms";
    case AnalysisState::Gps:
        return "gps_ms";
    }
    return "faces_ms";
}
}

bool AnalysisState::isDue(qint64 mediaId, qint64 mtimeMs, Step step) const
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT mtime_ms, %1 FROM analysis_state WHERE media_id = ?").arg(QString::fromLatin1(column(step))));
    q.addBindValue(mediaId);
    if (!q.exec() || !q.next()) {
        return true;
    }
    return q.value(0).toLongLong() != mtimeMs || q.value(1).isNull();
}

void AnalysisState::markDone(qint64 mediaId, qint64 mtimeMs, Step step, qint64 nowMs)
{
    QSqlQuery q(Database::connection());
    // a row written for an older version of the file starts over: the marks of the other steps do not carry over
    q.prepare(QStringLiteral("INSERT INTO analysis_state(media_id, mtime_ms, %1) VALUES (?, ?, ?)"
                             " ON CONFLICT(media_id) DO UPDATE SET"
                             " faces_ms = CASE WHEN mtime_ms = excluded.mtime_ms THEN faces_ms END,"
                             " classify_ms = CASE WHEN mtime_ms = excluded.mtime_ms THEN classify_ms END,"
                             " ocr_ms = CASE WHEN mtime_ms = excluded.mtime_ms THEN ocr_ms END,"
                             " gps_ms = CASE WHEN mtime_ms = excluded.mtime_ms THEN gps_ms END,"
                             " mtime_ms = excluded.mtime_ms, %1 = excluded.%1")
                  .arg(QString::fromLatin1(column(step))));
    q.addBindValue(mediaId);
    q.addBindValue(mtimeMs);
    q.addBindValue(nowMs);
    q.exec();
}

void AnalysisState::reset(qint64 mediaId)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("DELETE FROM analysis_state WHERE media_id = ?"));
    q.addBindValue(mediaId);
    q.exec();
}

void AnalysisState::setOcrText(qint64 mediaId, const QString &text)
{
    QSqlQuery q(Database::connection());
    if (text.trimmed().isEmpty()) {
        q.prepare(QStringLiteral("DELETE FROM media_ocr WHERE media_id = ?"));
        q.addBindValue(mediaId);
    } else {
        q.prepare(QStringLiteral("INSERT INTO media_ocr(media_id, text) VALUES (?, ?) ON CONFLICT(media_id) DO UPDATE SET text = excluded.text"));
        q.addBindValue(mediaId);
        q.addBindValue(text);
    }
    q.exec();
}

QString AnalysisState::ocrText(qint64 mediaId) const
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("SELECT text FROM media_ocr WHERE media_id = ?"));
    q.addBindValue(mediaId);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}
