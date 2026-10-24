#include "ModelLocator.h"

#include <QFileInfo>
#include <QStandardPaths>

ModelLocator::ModelLocator(const QString &dir)
    : m_dir(dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/models") : dir)
{
}

QString ModelLocator::fileName(ModelKind kind)
{
    switch (kind) {
    case ModelKind::YuNet:
        return QStringLiteral("face_detection_yunet_2023mar.onnx");
    case ModelKind::SFace:
        return QStringLiteral("face_recognition_sface_2021dec.onnx");
    case ModelKind::EfficientNetLite0:
        return QStringLiteral("efficientnet-lite0.onnx");
    case ModelKind::EfficientNetLite2:
        return QStringLiteral("efficientnet-lite2.onnx");
    case ModelKind::ImageNetLabels:
        return QStringLiteral("imagenet_labels.txt");
    }
    return {};
}

std::optional<QString> ModelLocator::path(ModelKind kind) const
{
    const QString p = m_dir + QLatin1Char('/') + fileName(kind);
    return QFileInfo(p).isFile() ? std::optional<QString>(p) : std::nullopt;
}

QStringList ModelLocator::missing() const
{
    QStringList out;
    for (const ModelKind k : {ModelKind::YuNet, ModelKind::SFace, ModelKind::EfficientNetLite0, ModelKind::EfficientNetLite2, ModelKind::ImageNetLabels}) {
        if (!path(k)) {
            out << fileName(k);
        }
    }
    return out;
}
