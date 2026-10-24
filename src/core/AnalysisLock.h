#pragma once

#include <QString>
#include <memory>

// Only one analysis runs at a time (the GUI and the timer both start one). flock() on <dataDir>/analysis.lock;
// the kernel drops the lock when its holder dies, so a stale file of a dead process is simply taken over.
class AnalysisLock
{
public:
    static std::unique_ptr<AnalysisLock> tryAcquire(const QString &dataDir); // nullptr: held elsewhere or not writable
    ~AnalysisLock();
    AnalysisLock(const AnalysisLock &) = delete;
    AnalysisLock &operator=(const AnalysisLock &) = delete;

private:
    explicit AnalysisLock(int fd)
        : m_fd(fd)
    {
    }
    int m_fd;
};
