#include "KidsMode.h"
#include "TagController.h"

#include "SearchIndex.h"

#include <QSqlDatabase>
#include <QVariantMap>

#include "Database.h"
#include "MediaRepository.h"
#include "WriteQueue.h"
#include "XmpTags.h"

TagController::TagController(QObject *parent)
    : QObject(parent)
{
}

void TagController::reindex(const QList<qint64> &ids) const
{
    SearchIndex index;
    for (const qint64 id : ids) {
        index.reindexMedia(id);
    }
}

void TagController::setWriteToFiles(bool on)
{
    if (m_writeToFiles != on) {
        m_writeToFiles = on;
        Q_EMIT writeToFilesChanged();
    }
}

void TagController::setQueueState(int pending, int parked)
{
    if (pending != m_queuePending || parked != m_queueParked) {
        m_queuePending = pending;
        m_queueParked = parked;
        Q_EMIT queueChanged();
    }
}

void TagController::queueFiles(const QList<qint64> &ids) const
{
    if (!m_writeToFiles) {
        return;
    }
    MediaRepository repo;
    QStringList paths;
    for (const qint64 id : ids) {
        if (const auto rec = repo.get(id); rec && XmpTags::supportsWriting(rec->path)) {
            paths << rec->path;
        }
    }
    if (!paths.isEmpty()) {
        WriteQueue::enqueue(paths);
    }
}

void TagController::addTags(const QList<qint64> &ids, const QString &input)
{
    if (KidsMode::active()) {
        return;
    }
    const QStringList names = TagRepository::splitInput(input);
    if (names.isEmpty() || ids.isEmpty()) {
        return;
    }
    QSqlDatabase db = Database::connection();
    db.transaction();
    for (const QString &n : names) {
        m_tags.addManual(ids, n);
    }
    db.commit();
    queueFiles(ids);
    reindex(ids);
    Q_EMIT tagsChanged();
}

void TagController::removeTag(const QList<qint64> &ids, const QString &name)
{
    if (KidsMode::active()) {
        return;
    }
    QSqlDatabase db = Database::connection();
    db.transaction();
    m_tags.remove(ids, name, TagSource::Manual);
    m_tags.remove(ids, name, TagSource::Auto);
    db.commit();
    queueFiles(ids);
    reindex(ids);
    Q_EMIT tagsChanged();
}

void TagController::renameTag(const QString &from, const QString &to)
{
    if (KidsMode::active()) {
        return;
    }
    const QList<qint64> affected = m_tags.rename(from, to);
    queueFiles(affected);
    reindex(affected);
    Q_EMIT tagsChanged();
}

void TagController::setColor(const QString &name, const QString &color)
{
    if (KidsMode::active()) {
        return;
    }
    m_tags.setColor(name, color);
    Q_EMIT tagsChanged();
}

QVariantList TagController::tagsOf(qint64 id) const
{
    QVariantList out;
    for (const MediaTag &t : m_tags.tagsOf(id)) {
        out.append(QVariantMap{{QStringLiteral("name"), t.name},
                               {QStringLiteral("color"), t.color},
                               {QStringLiteral("source"), static_cast<int>(t.source)},
                               {QStringLiteral("confidence"), t.confidence.value_or(1.0)}});
    }
    return out;
}

QVariantList TagController::tagCounts(double minConfidence) const
{
    QVariantList out;
    for (const TagCount &c : m_tags.counts(minConfidence)) {
        out.append(QVariantMap{{QStringLiteral("name"), c.name},
                               {QStringLiteral("color"), c.color},
                               {QStringLiteral("count"), c.count},
                               {QStringLiteral("sampleMediaId"), c.sampleMediaId}});
    }
    return out;
}

QStringList TagController::suggest(const QString &prefix) const
{
    return m_tags.suggest(prefix);
}

bool TagController::canWriteToFile(qint64 id) const
{
    const auto rec = MediaRepository().get(id);
    return m_writeToFiles && rec && XmpTags::supportsWriting(rec->path);
}
