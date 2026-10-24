#include "FaceRepository.h"

#include <QDateTime>
#include <QSqlDatabase>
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

void run(const QString &sql, const QVariantList &binds = {})
{
    QSqlQuery q = prepared(sql, binds);
    q.exec();
}

FaceRecord fromQuery(const QSqlQuery &q)
{
    FaceRecord f;
    f.id = q.value(0).toLongLong();
    f.mediaId = q.value(1).toLongLong();
    f.personId = q.value(2).toLongLong();
    f.box = QRectF(q.value(3).toDouble(), q.value(4).toDouble(), q.value(5).toDouble(), q.value(6).toDouble());
    f.confidence = q.value(7).toDouble();
    f.embedding = q.value(8).toByteArray();
    f.version = q.value(9).toString();
    return f;
}

const QString kFaceColumns = QStringLiteral("id, media_id, person_id, x, y, w, h, confidence, embedding, embedding_version");

}

QList<qint64> FaceRepository::addFaces(qint64 mediaId, const QList<FaceRecord> &faces)
{
    QList<qint64> ids;
    QSqlDatabase db = Database::connection();
    db.transaction();
    for (const FaceRecord &f : faces) {
        QSqlQuery q = prepared(QStringLiteral("INSERT INTO faces(media_id, person_id, x, y, w, h, confidence, embedding, embedding_version)"
                                              " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                               {mediaId, f.personId > 0 ? QVariant(f.personId) : QVariant(), f.box.x(), f.box.y(), f.box.width(), f.box.height(), f.confidence,
                                f.embedding, f.version});
        ids << (q.exec() ? q.lastInsertId().toLongLong() : 0);
    }
    db.commit();
    return ids;
}

QList<FaceRecord> FaceRepository::facesOf(qint64 mediaId) const
{
    QList<FaceRecord> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM faces WHERE media_id = ? ORDER BY id").arg(kFaceColumns), {mediaId});
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    }
    return out;
}

QList<FaceRecord> FaceRepository::facesOfPerson(qint64 personId) const
{
    QList<FaceRecord> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM faces WHERE person_id = ? ORDER BY id").arg(kFaceColumns), {personId});
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    }
    return out;
}

QList<FaceRecord> FaceRepository::allFaces(const QString &version) const
{
    QList<FaceRecord> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT %1 FROM faces WHERE embedding_version = ? AND embedding IS NOT NULL ORDER BY id").arg(kFaceColumns), {version});
    if (q.exec()) {
        while (q.next()) {
            out.append(fromQuery(q));
        }
    }
    return out;
}

QStringList FaceRepository::embeddingVersions() const
{
    QStringList out;
    QSqlQuery q = prepared(QStringLiteral("SELECT DISTINCT embedding_version FROM faces WHERE embedding_version IS NOT NULL ORDER BY 1"));
    if (q.exec()) {
        while (q.next()) {
            out << q.value(0).toString();
        }
    }
    return out;
}

void FaceRepository::clearFacesOf(qint64 mediaId)
{
    run(QStringLiteral("DELETE FROM faces WHERE media_id = ?"), {mediaId});
}

qint64 FaceRepository::createPerson(const QString &embeddingVersion)
{
    QSqlQuery q = prepared(QStringLiteral("INSERT INTO persons(created_ms, embedding_version) VALUES (?, ?)"), {QDateTime::currentMSecsSinceEpoch(), embeddingVersion});
    return q.exec() ? q.lastInsertId().toLongLong() : 0;
}

void FaceRepository::assignFace(qint64 faceId, qint64 personId)
{
    run(QStringLiteral("UPDATE faces SET person_id = ? WHERE id = ?"), {personId > 0 ? QVariant(personId) : QVariant(), faceId});
}

void FaceRepository::setPersonEmbedding(qint64 personId, const QByteArray &embedding, const QString &version)
{
    run(QStringLiteral("UPDATE persons SET embedding = ?, embedding_version = ? WHERE id = ?"), {embedding, version, personId});
}

QList<PersonInfo> FaceRepository::persons() const
{
    QList<PersonInfo> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT id FROM persons ORDER BY (name IS NULL OR name = ''), name COLLATE NOCASE, id"));
    QList<qint64> ids;
    if (q.exec()) {
        while (q.next()) {
            ids << q.value(0).toLongLong();
        }
    }
    for (const qint64 id : std::as_const(ids)) {
        if (const auto p = person(id)) {
            out.append(*p);
        }
    }
    return out;
}

std::optional<PersonInfo> FaceRepository::person(qint64 personId) const
{
    QSqlQuery q = prepared(QStringLiteral("SELECT name, embedding, embedding_version FROM persons WHERE id = ?"), {personId});
    if (!q.exec() || !q.next()) {
        return std::nullopt;
    }
    PersonInfo p;
    p.id = personId;
    p.name = q.value(0).toString();
    p.embedding = q.value(1).toByteArray();
    p.embeddingVersion = q.value(2).toString();
    QSqlQuery c = prepared(QStringLiteral("SELECT COUNT(*), COUNT(DISTINCT media_id) FROM faces WHERE person_id = ?"), {personId});
    if (c.exec() && c.next()) {
        p.faceCount = c.value(0).toInt();
        p.imageCount = c.value(1).toInt();
    }
    QSqlQuery cover = prepared(QStringLiteral("SELECT id, media_id FROM faces WHERE person_id = ? ORDER BY w * h * confidence DESC, id LIMIT 1"), {personId});
    if (cover.exec() && cover.next()) {
        p.coverFaceId = cover.value(0).toLongLong();
        p.coverMediaId = cover.value(1).toLongLong();
    }
    return p;
}

QStringList FaceRepository::personNamesOf(qint64 mediaId) const
{
    QStringList out;
    QSqlQuery q = prepared(QStringLiteral("SELECT DISTINCT p.name FROM faces f JOIN persons p ON p.id = f.person_id"
                                          " WHERE f.media_id = ? AND p.name IS NOT NULL AND p.name != '' ORDER BY p.name COLLATE NOCASE"),
                           {mediaId});
    if (q.exec()) {
        while (q.next()) {
            out << q.value(0).toString();
        }
    }
    return out;
}

QList<qint64> FaceRepository::mediaOfPerson(qint64 personId) const
{
    QList<qint64> out;
    QSqlQuery q = prepared(QStringLiteral("SELECT DISTINCT media_id FROM faces WHERE person_id = ? ORDER BY media_id"), {personId});
    if (q.exec()) {
        while (q.next()) {
            out << q.value(0).toLongLong();
        }
    }
    return out;
}

FaceRepository::RenameResult FaceRepository::rename(qint64 personId, const QString &name)
{
    const QString n = name.trimmed();
    RenameResult r;
    if (n.isEmpty()) {
        return r;
    }
    QSqlQuery q = prepared(QStringLiteral("SELECT id FROM persons WHERE name = ? COLLATE NOCASE AND id != ?"), {n, personId});
    if (q.exec() && q.next()) {
        r.kind = RenameResult::WouldMerge;
        r.otherId = q.value(0).toLongLong();
        return r;
    }
    run(QStringLiteral("UPDATE persons SET name = ? WHERE id = ?"), {n, personId});
    r.kind = RenameResult::Renamed;
    return r;
}

void FaceRepository::merge(qint64 from, qint64 into)
{
    if (from == into || !person(from) || !person(into)) {
        return;
    }
    QSqlDatabase db = Database::connection();
    db.transaction();
    run(QStringLiteral("UPDATE faces SET person_id = ? WHERE person_id = ?"), {into, from});
    run(QStringLiteral("DELETE FROM persons WHERE id = ?"), {from});
    db.commit();
}

int FaceRepository::removeOrphanPersons()
{
    QSqlQuery q = prepared(QStringLiteral("DELETE FROM persons WHERE id NOT IN (SELECT DISTINCT person_id FROM faces WHERE person_id IS NOT NULL)"));
    return q.exec() ? q.numRowsAffected() : 0;
}
