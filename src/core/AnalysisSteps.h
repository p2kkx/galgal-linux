#pragma once

#include <QImage>
#include <QList>
#include <QPair>
#include <QRectF>
#include <QString>
#include <QVector>
#include <memory>
#include <optional>

struct DetectedFace {
    QRectF box;        // fractions of the picture (0…1)
    double confidence = 0;
    QList<QPointF> landmarks; // right eye, left eye, nose, right and left mouth corner (fractions); empty if unknown
};

class FaceDetector
{
public:
    virtual ~FaceDetector() = default;
    virtual QList<DetectedFace> detect(const QImage &upright) = 0;
};

class FaceEmbedder
{
public:
    virtual ~FaceEmbedder() = default;
    virtual std::optional<QVector<float>> embed(const QImage &faceCrop) = 0; // L2 normalised
    virtual QString version() const = 0;
    // Embedding of a detected face of `upright`. The default crops the box with a 20 % margin (faces under 16 px give
    // nothing); implementations that can align by the landmarks override it.
    virtual std::optional<QVector<float>> embedFace(const QImage &upright, const DetectedFace &face);
};

class ImageClassifier
{
public:
    virtual ~ImageClassifier() = default;
    virtual QList<QPair<QString, double>> classify(const QImage &image, int maxResults) = 0;
};

class OcrEngine
{
public:
    virtual ~OcrEngine() = default;
    virtual QString recognize(const QImage &image) = 0; // not thread safe: one engine per thread
};

namespace FaceMath {
bool l2Normalize(QVector<float> &v); // false (v untouched) for empty or zero vectors
double cosine(const QVector<float> &a, const QVector<float> &b); // -2 for different lengths or empty vectors
QByteArray toBytes(const QVector<float> &v);
QVector<float> fromBytes(const QByteArray &b);
}
