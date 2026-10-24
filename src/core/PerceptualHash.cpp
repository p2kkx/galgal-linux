#include "PerceptualHash.h"

#include <bit>
#include <cmath>

std::optional<quint64> PerceptualHash::dHash(const QImage &upright)
{
    if (upright.isNull() || upright.width() < 8 || upright.height() < 8) {
        return std::nullopt;
    }
    const QImage g = upright.convertToFormat(QImage::Format_Grayscale8).scaled(9, 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double sum = 0, sumSq = 0;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 9; ++x) {
            const double v = qGray(g.pixel(x, y));
            sum += v;
            sumSq += v * v;
        }
    }
    const double mean = sum / 72.0;
    if (std::sqrt(std::max(0.0, sumSq / 72.0 - mean * mean)) < 4.0) {
        return std::nullopt;
    }
    quint64 h = 0;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            h = (h << 1) | (qGray(g.pixel(x, y)) > qGray(g.pixel(x + 1, y)) ? 1u : 0u);
        }
    }
    return h;
}

int PerceptualHash::hamming(quint64 a, quint64 b)
{
    return std::popcount(a ^ b);
}
