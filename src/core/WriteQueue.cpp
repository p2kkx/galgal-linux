#include "WriteQueue.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>

#include "Database.h"
#include "TagRepository.h"
#include "XmpTags.h"

namespace {

constexpr qint64 kParked = std::numeric_limits<qint64>::max();
constexpr qint64 kBackoffBaseMs = 30'000;

std::mutex s_mutex;
std::condition_variable s_wake;
std::atomic_bool s_stop{false};
quint64 s_enqueued = 0; // bumped by enqueue() so the worker does not miss a wake-up

qint64 scalar(const QString &sql)
{
    QSqlQuery q(Database::connection());
    return q.exec(sql) && q.next() ? q.value(0).toLongLong() : 0;
}

struct Due {
    qint64 id;
    QString path;
    int attempts;
    qint64 generation;
};

}

WriteQueue::WriteQueue(QObject *parent)
    : QObject(parent)
{
}

WriteQueue::~WriteQueue()
{
    stop();
}

void WriteQueue::enqueue(const QStringList &paths)
{
    {
        QSqlDatabase db = Database::connection();
        db.transaction();
        for (const QString &p : paths) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral("INSERT INTO write_queue(media_path, created_ms, next_try_ms) VALUES (?, ?, 0)"
                                     " ON CONFLICT(media_path) DO UPDATE SET next_try_ms = 0, attempts = 0, generation = generation + 1"));
            q.addBindValue(p);
            q.addBindValue(QDateTime::currentMSecsSinceEpoch());
            if (!q.exec()) {
                qWarning("write_queue insert failed: %s", qPrintable(q.lastError().text()));
            }
        }
        db.commit();
    }
    {
        std::lock_guard lock(s_mutex);
        ++s_enqueued;
    }
    s_wake.notify_all();
}

int WriteQueue::processDue(qint64 nowMs)
{
    return processDueImpl(nowMs, false);
}

int WriteQueue::processDueImpl(qint64 nowMs, bool honourStop)
{
    QList<Due> due;
    {
        QSqlQuery q(Database::connection());
        q.prepare(QStringLiteral("SELECT id, media_path, attempts, generation FROM write_queue WHERE next_try_ms <= ? ORDER BY id"));
        q.addBindValue(nowMs);
        if (q.exec()) {
            while (q.next()) {
                due.append({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toInt(), q.value(3).toLongLong()});
            }
        }
    }
    TagRepository repo;
    int handled = 0;
    for (const Due &d : std::as_const(due)) {
        if (honourStop && s_stop.load()) {
            break; // the rest stays queued for the next start
        }
        ++handled;
        qint64 mediaId = 0;
        {
            QSqlQuery q(Database::connection());
            q.prepare(QStringLiteral("SELECT id FROM media WHERE path = ?"));
            q.addBindValue(d.path);
            if (q.exec() && q.next()) {
                mediaId = q.value(0).toLongLong();
            }
        }
        XmpWriteResult result = XmpWriteResult::Ok;
        if (mediaId) {
            QStringList manual, autoLabels;
            for (const MediaTag &t : repo.tagsOf(mediaId)) {
                (t.source == TagSource::Manual ? manual : autoLabels) << t.name;
            }
            // automatic tags the user removed (or renamed away) in galgal must leave the file too
            result = XmpTags::writeManual(d.path, manual, QCoreApplication::applicationVersion(), autoLabels);
        }
        if (const auto hook = testHookAfterWrite) {
            hook(d.path);
        }
        QSqlQuery q(Database::connection());
        if (result == XmpWriteResult::Ok || result == XmpWriteResult::Unsupported) {
            // generation: a request that arrived while the file was being written must stay queued
            q.prepare(QStringLiteral("DELETE FROM write_queue WHERE id = ? AND generation = ?"));
            q.addBindValue(d.id);
            q.addBindValue(d.generation);
            if (result == XmpWriteResult::Unsupported) {
                Q_EMIT unsupported(d.path);
            }
        } else {
            const int attempts = d.attempts + 1;
            const qint64 next = attempts >= kMaxAttempts ? kParked : nowMs + (kBackoffBaseMs << attempts);
            q.prepare(QStringLiteral("UPDATE write_queue SET attempts = ?, last_error = ?, next_try_ms = ? WHERE id = ? AND generation = ?"));
            q.addBindValue(attempts);
            q.addBindValue(result == XmpWriteResult::ReadOnly ? QStringLiteral("not writable") : QStringLiteral("write failed"));
            q.addBindValue(next);
            q.addBindValue(d.id);
            q.addBindValue(d.generation);
        }
        q.exec();
    }
    if (handled > 0) {
        const int pending = pendingCount();
        Q_EMIT progress(pending, parkedCount());
        if (pending == 0) {
            Q_EMIT idle();
        }
    }
    return handled;
}

int WriteQueue::pendingCount() const
{
    return static_cast<int>(scalar(QStringLiteral("SELECT COUNT(*) FROM write_queue WHERE next_try_ms < %1").arg(kParked)));
}

int WriteQueue::parkedCount() const
{
    return static_cast<int>(scalar(QStringLiteral("SELECT COUNT(*) FROM write_queue WHERE next_try_ms = %1").arg(kParked)));
}

void WriteQueue::start()
{
    if (m_running) {
        return;
    }
    {
        std::lock_guard lock(s_mutex);
        s_stop = false;
    }
    m_running = true;
    m_worker = std::thread([this] { run(); });
}

void WriteQueue::requestStop()
{
    {
        std::lock_guard lock(s_mutex);
        s_stop = true;
    }
    s_wake.notify_all();
}

void WriteQueue::stop()
{
    if (!m_running) {
        return;
    }
    requestStop();
    m_worker.join();
    m_running = false;
}

void WriteQueue::run()
{
    quint64 seen = 0;
    for (;;) {
        {
            std::lock_guard lock(s_mutex);
            if (s_stop) {
                return;
            }
            seen = s_enqueued;
        }
        processDueImpl(QDateTime::currentMSecsSinceEpoch(), true);
        const qint64 next = scalar(QStringLiteral("SELECT COALESCE(MIN(next_try_ms), %1) FROM write_queue WHERE next_try_ms < %1").arg(kParked));
        std::unique_lock lock(s_mutex);
        const auto woken = [&] { return s_stop || s_enqueued != seen; };
        if (next == kParked) {
            s_wake.wait(lock, woken);
        } else {
            const qint64 waitMs = qMax<qint64>(next - QDateTime::currentMSecsSinceEpoch(), 0);
            s_wake.wait_for(lock, std::chrono::milliseconds(waitMs), woken);
        }
    }
}
