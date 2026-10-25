#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

// QML bridge for "Open with galgal": files from the command line and from a second instance.
class OpenFileController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList startupFiles READ startupFiles CONSTANT)

public:
    explicit OpenFileController(const QStringList &startupFiles, QObject *parent = nullptr)
        : QObject(parent)
        , m_startup(startupFiles)
    {
    }
    QStringList startupFiles() const { return m_startup; }

    // {mediaId, known, folder, error}
    Q_INVOKABLE QVariantMap open(const QString &path);
    Q_INVOKABLE void clearTemporary();
    // A second instance sent these (already resolved) files; empty = just bring the window forward.
    void deliver(const QStringList &paths) { Q_EMIT openRequested(paths); }

Q_SIGNALS:
    void openRequested(const QStringList &paths);

private:
    QStringList m_startup;
};
