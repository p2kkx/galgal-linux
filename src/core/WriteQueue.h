#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <thread>

// Persistent queue (table write_queue) of image files whose manual tags still have to be written as XMP.
// The database is always current; the files follow. Rows survive restarts.
class WriteQueue : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMaxAttempts = 5;

    explicit WriteQueue(QObject *parent = nullptr);
    ~WriteQueue() override;

    // Idempotent per path; also gives a parked file a fresh start and wakes the worker.
    static void enqueue(const QStringList &paths);

    // Processes all rows due at `nowMs` synchronously and returns how many were handled.
    int processDue(qint64 nowMs);
    void start(); // background worker, no-op if running
    void stop();  // joins the worker, no-op if not running
    int pendingCount() const; // rows that will be retried
    int parkedCount() const;  // rows that gave up after kMaxAttempts

Q_SIGNALS:
    void progress(int pending, int parked);
    void unsupported(const QString &path); // format without a write path: tags stay in the database only
    void idle();                           // a processing pass emptied the queue

private:
    void run();

    std::thread m_worker;
    bool m_running = false;
};
