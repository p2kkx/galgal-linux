#pragma once

#include <QString>
#include <QStringList>
#include <optional>

enum class ModelKind { YuNet, SFace, EfficientNetLite0, EfficientNetLite2, ImageNetLabels };

// The ML models are not part of the repository; they live in <app data>/models (see scripts/fetch-models.sh).
class ModelLocator
{
public:
    explicit ModelLocator(const QString &dir = {}); // empty = default folder
    QString dir() const { return m_dir; }
    static QString fileName(ModelKind kind);
    std::optional<QString> path(ModelKind kind) const; // only for existing files
    QStringList missing() const;                        // file names of every model that is not there

private:
    QString m_dir;
};
