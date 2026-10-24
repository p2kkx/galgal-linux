#include "AnalysisSteps.h"

#include <cmath>
#include <cstring>

std::optional<QVector<float>> FaceEmbedder::embedFace(const QImage &upright, const DetectedFace &face)
{
    const QRectF px(face.box.x() * upright.width(), face.box.y() * upright.height(), face.box.width() * upright.width(), face.box.height() * upright.height());
    const QRectF grown = px.adjusted(-px.width() * 0.2, -px.height() * 0.2, px.width() * 0.2, px.height() * 0.2);
    const QRect crop = grown.toAlignedRect().intersected(upright.rect());
    if (crop.width() < 16 || crop.height() < 16) {
        return std::nullopt;
    }
    return embed(upright.copy(crop));
}

namespace FaceMath {

bool l2Normalize(QVector<float> &v)
{
    double sum = 0;
    for (const float f : std::as_const(v)) {
        sum += double(f) * f;
    }
    if (v.isEmpty() || sum <= 0) {
        return false;
    }
    const float inv = float(1.0 / std::sqrt(sum));
    for (float &f : v) {
        f *= inv;
    }
    return true;
}

double cosine(const QVector<float> &a, const QVector<float> &b)
{
    if (a.isEmpty() || a.size() != b.size()) {
        return -2;
    }
    double dot = 0, na = 0, nb = 0;
    for (qsizetype i = 0; i < a.size(); ++i) {
        dot += double(a[i]) * b[i];
        na += double(a[i]) * a[i];
        nb += double(b[i]) * b[i];
    }
    return na > 0 && nb > 0 ? dot / std::sqrt(na * nb) : -2;
}

QByteArray toBytes(const QVector<float> &v)
{
    return QByteArray(reinterpret_cast<const char *>(v.constData()), v.size() * qsizetype(sizeof(float)));
}

QVector<float> fromBytes(const QByteArray &b)
{
    QVector<float> v(b.size() / qsizetype(sizeof(float)));
    std::memcpy(v.data(), b.constData(), v.size() * sizeof(float));
    return v;
}

}
