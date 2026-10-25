#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QVariantMap>
#include <functional>
#include <optional>

#include "MediaRepository.h"

// Prepares "Share…": which files go out (cloud pictures are downloaded first), their MIME type, and whether the files
// carry tags, people or a location that the recipient would see. The share menu itself is KDE Purpose (QML).
class ShareController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    // Gives a local copy of a cloud-only row (nullopt: not reachable); a null function = no cloud access
    using CloudFile = std::function<std::optional<QString>(const MediaRecord &)>;
    explicit ShareController(CloudFile cloudFile, QObject *parent = nullptr);
    ~ShareController() override;

    bool available() const { return purposeAvailable(); }
    static bool purposeAvailable(); // the QML module org.kde.purpose is installed

    // Emits prepared({urls: [file:// URLs], mimeType, missing, hasMetadata}) – missing counts ids without a readable file.
    Q_INVOKABLE void prepare(const QList<qint64> &ids);

Q_SIGNALS:
    void prepared(const QVariantMap &result);

private:
    QVariantMap compute(const QList<qint64> &ids) const;
    CloudFile m_cloud;
    QFutureWatcher<QVariantMap> m_watcher;
};
