#pragma once

#include <QList>
#include <QtGlobal>
#include <random>

// Endless random order without repeats: every cycle shows each picture once, and the first picture of a new cycle is
// never the last of the previous one.
class ShuffleQueue
{
public:
    explicit ShuffleQueue(const QList<qint64> &ids, unsigned seed = std::random_device{}());
    qint64 next(); // 0 for an empty queue
    int cycleSize() const { return int(m_ids.size()); }

private:
    void refill();
    QList<qint64> m_ids, m_pending;
    qint64 m_last = 0;
    std::mt19937 m_rng;
};
