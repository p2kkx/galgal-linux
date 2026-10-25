#include "SearchIndex.h"

#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimeZone>
#include <QVariant>

#include "AnalysisState.h"
#include "Database.h"
#include "FaceRepository.h"
#include "TagRepository.h"

namespace {

struct Row {
    QString name, tags, people, ocr;
};

void insertRow(QSqlQuery &q, qint64 id, const Row &r)
{
    q.addBindValue(id);
    q.addBindValue(id);
    q.addBindValue(r.name);
    q.addBindValue(r.tags);
    q.addBindValue(r.people);
    q.addBindValue(r.ocr);
    q.exec();
}

Row rowFor(const MediaRecord &m, double minConfidence)
{
    Row r;
    r.name = m.name;
    QStringList tags;
    for (const MediaTag &t : TagRepository().tagsOf(m.id)) {
        if (t.source == TagSource::Manual || (t.confidence && *t.confidence >= minConfidence)) {
            tags << t.name;
        }
    }
    r.tags = tags.join(QLatin1Char(' '));
    QStringList people = FaceRepository().personNamesOf(m.id);
    people << TagRepository().peopleOf(m.id);
    r.people = people.join(QLatin1Char(' '));
    r.ocr = AnalysisState().ocrText(m.id);
    return r;
}

// rowid = media id: deleting by it is an index lookup (media_id itself is UNINDEXED and every delete by it scans the table)
const QString kInsert = QStringLiteral("INSERT INTO search_fts(rowid, media_id, name, tags, people, ocr) VALUES (?, ?, ?, ?, ?, ?)");

}

void SearchIndex::reindexMedia(qint64 mediaId)
{
    const auto m = MediaRepository().get(mediaId);
    remove(mediaId);
    if (!m) {
        return;
    }
    QSqlQuery q(Database::connection());
    q.prepare(kInsert);
    insertRow(q, mediaId, rowFor(*m, m_minConfidence));
}

void SearchIndex::remove(qint64 mediaId)
{
    QSqlQuery q(Database::connection());
    q.prepare(QStringLiteral("DELETE FROM search_fts WHERE rowid = ?"));
    q.addBindValue(mediaId);
    q.exec();
}

void SearchIndex::reindexAll()
{
    QSqlDatabase db = Database::connection();
    db.transaction();
    QSqlQuery(db).exec(QStringLiteral("DELETE FROM search_fts"));
    QSqlQuery q(db);
    q.prepare(kInsert);
    for (const MediaRecord &m : MediaRepository().list(SortMode::Name, MediaFilter{})) {
        insertRow(q, m.id, rowFor(m, m_minConfidence));
    }
    db.commit();
}

void SearchIndex::syncMissing()
{
    QSqlDatabase db = Database::connection();
    // entries of rows that are gone, and entries written before the rowid was the media id
    QSqlQuery(db).exec(QStringLiteral("DELETE FROM search_fts WHERE rowid NOT IN (SELECT id FROM media) OR rowid != media_id"));
    QList<qint64> missing;
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT id FROM media WHERE external = 0 AND id NOT IN (SELECT rowid FROM search_fts)"))) {
        while (q.next()) {
            missing << q.value(0).toLongLong();
        }
    }
    if (missing.isEmpty()) {
        return;
    }
    // batches: the write lock is never held for long, other writers (scanner, tag edits) get their turn
    constexpr int kBatch = 500;
    for (qsizetype i = 0; i < missing.size(); i += kBatch) {
        db.transaction();
        for (qsizetype j = i; j < std::min<qsizetype>(i + kBatch, missing.size()); ++j) {
            reindexMedia(missing[j]);
        }
        db.commit();
    }
}

QString SearchIndex::matchExpression(const SearchQuery &query)
{
    QStringList columns;
    if (query.useName) {
        columns << QStringLiteral("name");
    }
    if (query.useTags) {
        columns << QStringLiteral("tags");
    }
    if (query.usePeople) {
        columns << QStringLiteral("people");
    }
    if (query.useOcr) {
        columns << QStringLiteral("ocr");
    }
    // only letters and digits survive: every FTS operator and quote is gone before the text reaches the MATCH
    static const QRegularExpression word(QStringLiteral("[\\p{L}\\p{N}]+"));
    QStringList terms;
    for (auto it = word.globalMatch(query.text); it.hasNext();) {
        terms << QLatin1Char('"') + it.next().captured() + QLatin1Char('"');
    }
    if (columns.isEmpty() || terms.isEmpty()) {
        return {};
    }
    terms.last() += QLatin1Char('*');
    return QLatin1Char('{') + columns.join(QLatin1Char(' ')) + QStringLiteral("}: (") + terms.join(QLatin1Char(' ')) + QLatin1Char(')');
}

MediaFilter SearchIndex::filterFor(const SearchQuery &query)
{
    MediaFilter f;
    f.fts = matchExpression(query);
    if (query.from) {
        f.smartFrom = query.from->startOfDay().toMSecsSinceEpoch();
    }
    if (query.to) {
        f.smartTo = query.to->endOfDay().toMSecsSinceEpoch();
    }
    return f;
}

QList<qint64> SearchIndex::search(const SearchQuery &query) const
{
    QList<qint64> ids;
    for (const MediaRecord &m : MediaRepository().list(query.sort, filterFor(query))) {
        ids << m.id;
    }
    return ids;
}
