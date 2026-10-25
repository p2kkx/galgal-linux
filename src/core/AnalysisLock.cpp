#include "AnalysisLock.h"

#include <QCoreApplication>
#include <QDir>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

std::unique_ptr<AnalysisLock> AnalysisLock::tryAcquire(const QString &dataDir, const QString &name)
{
    if (!QDir().mkpath(dataDir)) {
        return nullptr;
    }
    const QByteArray path = QDir(dataDir).filePath(name + QStringLiteral(".lock")).toLocal8Bit();
    const int fd = ::open(path.constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) {
        return nullptr;
    }
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(fd);
        return nullptr;
    }
    // for humans and diagnostics only: the lock itself is the flock
    const QByteArray pid = QByteArray::number(QCoreApplication::applicationPid()) + '\n';
    if (::ftruncate(fd, 0) == 0) {
        [[maybe_unused]] const ssize_t n = ::pwrite(fd, pid.constData(), size_t(pid.size()), 0);
    }
    return std::unique_ptr<AnalysisLock>(new AnalysisLock(fd));
}

AnalysisLock::~AnalysisLock()
{
    ::flock(m_fd, LOCK_UN);
    ::close(m_fd);
}
