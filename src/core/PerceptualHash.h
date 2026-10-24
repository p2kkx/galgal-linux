#pragma once

#include <QImage>
#include <optional>

namespace PerceptualHash {
// 64-bit difference hash: the picture as 9×8 grey values, one bit per "left pixel brighter than its right neighbour".
// nullopt for null, tiny (under 8 px) and flat pictures (grey values barely vary) - they would match everything.
std::optional<quint64> dHash(const QImage &upright);
int hamming(quint64 a, quint64 b);
}
