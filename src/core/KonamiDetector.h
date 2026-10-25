#pragma once

#include <QList>
#include <Qt>

// ↑ ↑ ↓ ↓ ← → ← → B A. A wrong key starts over (and counts as the first key if it is one).
class KonamiDetector
{
public:
    // true when `key` completes the sequence
    bool feed(int key)
    {
        static const QList<int> code{Qt::Key_Up, Qt::Key_Up, Qt::Key_Down, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right, Qt::Key_Left, Qt::Key_Right, Qt::Key_B, Qt::Key_A};
        if (key == code[m_at]) {
            if (++m_at == code.size()) {
                m_at = 0;
                return true;
            }
            return false;
        }
        // Up Up Up …: the third Up is still "the second Up" of a new attempt
        m_at = key == code[0] ? (m_at >= 1 && code[1] == key ? 2 : 1) : 0;
        return false;
    }

private:
    int m_at = 0;
};
