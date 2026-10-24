#include "TagRepository.h"

#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include "Database.h"

namespace {

// Qt has no nested transactions: if the caller already holds one, just join it.
struct Transaction {
    QSqlDatabase db;
    bool owns;
    explicit Transaction(QSqlDatabase d)
        : db(d)
        , owns(d.transaction())
    {
    }
    ~Transaction()
    {
        if (owns) {
            db.commit();
        }
    }
};

QSqlQuery prepared(const QString &sql)
{
    QSqlQuery q(Database::connection());
    if (!q.prepare(sql)) {
        qWarning("SQL prepare failed: %s (%s)", qPrintable(sql), qPrintable(q.lastError().text()));
    }
    return q;
}

bool run(QSqlQuery &q)
{
    if (!q.exec()) {
        qWarning("SQL failed: %s (%s)", qPrintable(q.lastQuery()), qPrintable(q.lastError().text()));
        return false;
    }
    return true;
}

QStringList normalise(const QStringList &names)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString &n : names) {
        const QString t = n.trimmed();
        if (!t.isEmpty() && !seen.contains(t.toCaseFolded())) {
            seen.insert(t.toCaseFolded());
            out << t;
        }
    }
    return out;
}

qint64 tagId(const QString &name)
{
    auto q = prepared(QStringLiteral("SELECT id FROM tags WHERE name = ?"));
    q.addBindValue(name);
    return run(q) && q.next() ? q.value(0).toLongLong() : 0;
}

qint64 ensureTag(const QString &name)
{
    if (const qint64 id = tagId(name)) {
        return id;
    }
    auto q = prepared(QStringLiteral("INSERT INTO tags(name) VALUES (?)"));
    q.addBindValue(name);
    return run(q) ? q.lastInsertId().toLongLong() : 0;
}

void removeOrphans()
{
    QSqlQuery q(Database::connection());
    q.exec(QStringLiteral("DELETE FROM tags WHERE id NOT IN (SELECT tag_id FROM media_tags)"));
}

void putEntry(qint64 mediaId, qint64 tag, TagSource source, const std::optional<double> &confidence, const QString &appVersion)
{
    auto q = prepared(QStringLiteral("INSERT OR REPLACE INTO media_tags(media_id, tag_id, source, confidence, app_version)"
                                     " VALUES (?, ?, ?, ?, ?)"));
    q.addBindValue(mediaId);
    q.addBindValue(tag);
    q.addBindValue(static_cast<int>(source));
    q.addBindValue(confidence ? QVariant(*confidence) : QVariant());
    q.addBindValue(appVersion.isEmpty() ? QVariant() : QVariant(appVersion));
    run(q);
}

// manual beats auto, then higher confidence
bool stronger(int sourceA, double confA, int sourceB, double confB)
{
    if (sourceA != sourceB) {
        return sourceA == static_cast<int>(TagSource::Manual);
    }
    return confA > confB;
}

}

QStringList TagRepository::splitInput(const QString &input)
{
    return normalise(input.split(QLatin1Char(';')));
}

QList<MediaTag> TagRepository::tagsOf(qint64 mediaId) const
{
    auto q = prepared(QStringLiteral("SELECT t.name, t.color, mt.source, mt.confidence, mt.app_version FROM media_tags mt"
                                     " JOIN tags t ON t.id = mt.tag_id WHERE mt.media_id = ?"
                                     " ORDER BY mt.source, t.name COLLATE NOCASE"));
    q.addBindValue(mediaId);
    QList<MediaTag> out;
    if (run(q)) {
        while (q.next()) {
            MediaTag t;
            t.name = q.value(0).toString();
            t.color = q.value(1).toString();
            t.source = static_cast<TagSource>(q.value(2).toInt());
            if (!q.value(3).isNull()) {
                t.confidence = q.value(3).toDouble();
            }
            t.appVersion = q.value(4).toString();
            out << t;
        }
    }
    return out;
}

void TagRepository::addManual(const QList<qint64> &mediaIds, const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) {
        return;
    }
    Transaction tx(Database::connection());
    const qint64 tag = ensureTag(n);
    for (const qint64 id : mediaIds) {
        putEntry(id, tag, TagSource::Manual, std::nullopt, {});
    }
}

void TagRepository::remove(const QList<qint64> &mediaIds, const QString &name, TagSource source)
{
    Transaction tx(Database::connection());
    const qint64 tag = tagId(name.trimmed());
    if (!tag) {
        return;
    }
    for (const qint64 id : mediaIds) {
        auto q = prepared(QStringLiteral("DELETE FROM media_tags WHERE media_id = ? AND tag_id = ? AND source = ?"));
        q.addBindValue(id);
        q.addBindValue(tag);
        q.addBindValue(static_cast<int>(source));
        run(q);
    }
    removeOrphans();
}

void TagRepository::replaceManual(qint64 mediaId, const QStringList &names)
{
    Transaction tx(Database::connection());
    auto del = prepared(QStringLiteral("DELETE FROM media_tags WHERE media_id = ? AND source = 0"));
    del.addBindValue(mediaId);
    run(del);
    for (const QString &n : normalise(names)) {
        putEntry(mediaId, ensureTag(n), TagSource::Manual, std::nullopt, {});
    }
    removeOrphans();
}

void TagRepository::replaceAuto(qint64 mediaId, const QList<MediaTag> &tags)
{
    Transaction tx(Database::connection());
    auto del = prepared(QStringLiteral("DELETE FROM media_tags WHERE media_id = ? AND source = 1"));
    del.addBindValue(mediaId);
    run(del);
    for (const MediaTag &t : tags) {
        const QString n = t.name.trimmed();
        if (n.isEmpty()) {
            continue;
        }
        const qint64 tag = ensureTag(n);
        auto manual = prepared(QStringLiteral("SELECT 1 FROM media_tags WHERE media_id = ? AND tag_id = ?"));
        manual.addBindValue(mediaId);
        manual.addBindValue(tag);
        if (run(manual) && manual.next()) {
            continue; // a manual entry (or an earlier auto entry of this call) wins
        }
        putEntry(mediaId, tag, TagSource::Auto, t.confidence, t.appVersion);
    }
    removeOrphans();
}

QList<TagCount> TagRepository::counts(double minConfidence) const
{
    const QString visible = QStringLiteral("(mt.source = 0 OR mt.confidence >= :min)");
    auto q = prepared(QStringLiteral("SELECT t.name, t.color, COUNT(*),"
                                     " (SELECT mt2.media_id FROM media_tags mt2 JOIN media m ON m.id = mt2.media_id"
                                     "  WHERE mt2.tag_id = t.id AND (mt2.source = 0 OR mt2.confidence >= :min)"
                                     "  ORDER BY m.smart_ms DESC LIMIT 1)"
                                     " FROM tags t JOIN media_tags mt ON mt.tag_id = t.id WHERE ")
                      + visible + QStringLiteral(" GROUP BY t.id ORDER BY COUNT(*) DESC, t.name COLLATE NOCASE"));
    q.bindValue(QStringLiteral(":min"), minConfidence);
    QList<TagCount> out;
    if (run(q)) {
        while (q.next()) {
            out.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toInt(), q.value(3).toLongLong()});
        }
    }
    return out;
}

QStringList TagRepository::suggest(const QString &prefix, int limit) const
{
    const QString p = prefix.trimmed();
    auto q = prepared(QStringLiteral("SELECT name FROM tags WHERE substr(name, 1, length(:p)) = :p COLLATE NOCASE"
                                     " ORDER BY name COLLATE NOCASE LIMIT :limit"));
    q.bindValue(QStringLiteral(":p"), p);
    q.bindValue(QStringLiteral(":limit"), limit);
    QStringList out;
    if (run(q)) {
        while (q.next()) {
            out << q.value(0).toString();
        }
    }
    return out;
}

QList<qint64> TagRepository::rename(const QString &from, const QString &to)
{
    const QString target = to.trimmed();
    Transaction tx(Database::connection());
    const qint64 fromId = tagId(from.trimmed());
    if (!fromId || target.isEmpty()) {
        return {};
    }
    const QList<qint64> affected = mediaIdsWithTag(from.trimmed());
    const qint64 toId = tagId(target);
    if (!toId || toId == fromId) {
        auto q = prepared(QStringLiteral("UPDATE tags SET name = ? WHERE id = ?"));
        q.addBindValue(target);
        q.addBindValue(fromId);
        run(q);
        return affected;
    }
    auto rows = prepared(QStringLiteral("SELECT media_id, source, confidence, app_version FROM media_tags WHERE tag_id = ?"));
    rows.addBindValue(fromId);
    if (run(rows)) {
        while (rows.next()) {
            const qint64 media = rows.value(0).toLongLong();
            const int source = rows.value(1).toInt();
            const double conf = rows.value(2).toDouble();
            auto existing = prepared(QStringLiteral("SELECT source, confidence FROM media_tags WHERE media_id = ? AND tag_id = ?"));
            existing.addBindValue(media);
            existing.addBindValue(toId);
            if (run(existing) && existing.next() && !stronger(source, conf, existing.value(0).toInt(), existing.value(1).toDouble())) {
                continue;
            }
            std::optional<double> c;
            if (!rows.value(2).isNull()) {
                c = conf;
            }
            putEntry(media, toId, static_cast<TagSource>(source), c, rows.value(3).toString());
        }
    }
    auto del = prepared(QStringLiteral("DELETE FROM tags WHERE id = ?"));
    del.addBindValue(fromId);
    run(del); // cascades to the remaining media_tags rows of the old tag
    return affected;
}

void TagRepository::setColor(const QString &name, const QString &color)
{
    auto q = prepared(QStringLiteral("UPDATE tags SET color = ? WHERE name = ?"));
    q.addBindValue(color.isEmpty() ? QVariant() : QVariant(color));
    q.addBindValue(name.trimmed());
    run(q);
}

QList<qint64> TagRepository::mediaIdsWithTag(const QString &name) const
{
    auto q = prepared(QStringLiteral("SELECT mt.media_id FROM media_tags mt JOIN tags t ON t.id = mt.tag_id WHERE t.name = ?"
                                     " ORDER BY mt.media_id"));
    q.addBindValue(name.trimmed());
    QList<qint64> out;
    if (run(q)) {
        while (q.next()) {
            out << q.value(0).toLongLong();
        }
    }
    return out;
}

QStringList TagRepository::peopleOf(qint64 mediaId) const
{
    auto q = prepared(QStringLiteral("SELECT name FROM media_people WHERE media_id = ? ORDER BY name COLLATE NOCASE"));
    q.addBindValue(mediaId);
    QStringList out;
    if (run(q)) {
        while (q.next()) {
            out << q.value(0).toString();
        }
    }
    return out;
}

void TagRepository::replacePeople(qint64 mediaId, const QStringList &names)
{
    Transaction tx(Database::connection());
    auto del = prepared(QStringLiteral("DELETE FROM media_people WHERE media_id = ?"));
    del.addBindValue(mediaId);
    run(del);
    for (const QString &n : normalise(names)) {
        auto q = prepared(QStringLiteral("INSERT OR IGNORE INTO media_people(media_id, name) VALUES (?, ?)"));
        q.addBindValue(mediaId);
        q.addBindValue(n);
        run(q);
    }
}
