#pragma once

#include <QLocalServer>
#include <QObject>
#include <QStringList>

// One window per user session: a second `galgal-linux <file>` hands its files to the running one and exits.
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(const QString &name, QObject *parent = nullptr);
    // Starts listening. False if another instance answers on this name. A socket left over from a crashed
    // instance (nobody answers) is replaced.
    bool listen();
    // Sends `paths` to the running instance (blocking, usable without an event loop). False if nobody listens.
    static bool sendToRunning(const QString &name, const QStringList &paths);
    static QString defaultName(); // per user

Q_SIGNALS:
    void filesReceived(const QStringList &paths);

private:
    QString m_name;
    QLocalServer m_server;
};
