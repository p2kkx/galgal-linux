#pragma once

#include <QSize>
#include <memory>

#include "AnalysisSteps.h"
#include "ModelLocator.h"

// Pure input preparation (planar float, channel-first), testable without models.
namespace Preprocess {
// BGR 0…255; long side at most 640, both sides rounded to multiples of 32 (at least 32). Empty for null images.
QVector<float> yunetInput(const QImage &img, QSize *size);
QVector<float> sfaceInput(const QImage &faceCrop);                     // 112×112, BGR 0…255
QVector<float> efficientNetInput(const QImage &img, int edge);         // edge×edge, RGB, (x − 127) / 128
// Class scores → probabilities: scores that already are (all ≥ 0, sum ≈ 1) stay, anything else goes through softmax.
QVector<double> probabilities(const QVector<float> &scores);
}

// nullptr when the model or the OpenCV build is missing.
std::unique_ptr<FaceDetector> createFaceDetector(const ModelLocator &models);
std::unique_ptr<FaceEmbedder> createFaceEmbedder(const ModelLocator &models);
std::unique_ptr<ImageClassifier> createImageClassifier(const ModelLocator &models, bool large /* Lite2 instead of Lite0 */);
