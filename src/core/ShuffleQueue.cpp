#include "ShuffleQueue.h"

#include <algorithm>

ShuffleQueue::ShuffleQueue(const QList<qint64> &ids, unsigned seed)
    : m_ids(ids)
    , m_rng(seed)
{
}

void ShuffleQueue::refill()
{
    m_pending = m_ids;
    std::shuffle(m_pending.begin(), m_pending.end(), m_rng);
    if (m_pending.size() > 1 && m_pending.last() == m_last) { // pending is consumed from the back
        std::swap(m_pending.last(), m_pending.first());
    }
}

qint64 ShuffleQueue::next()
{
    if (m_ids.isEmpty()) {
        return 0;
    }
    if (m_pending.isEmpty()) {
        refill();
    }
    m_last = m_pending.takeLast();
    return m_last;
}
