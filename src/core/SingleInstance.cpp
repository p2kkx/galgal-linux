#include "SingleInstance.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <unistd.h>

SingleInstance::SingleInstance(const QString &name, QObject *parent)
    : QObject(parent)
    , m_name(name)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, [this, socket] {
                const QJsonDocument doc = QJsonDocument::fromJson(socket->readAll());
                QStringList paths;
                for (const QJsonValue &v : doc.array()) {
                    if (v.isString()) {
                        paths << v.toString();
                    }
                }
                socket->deleteLater();
                Q_EMIT filesReceived(paths);
            });
        }
    });
}

QString SingleInstance::defaultName()
{
    if (qEnvironmentVariableIsSet("GALGAL_INSTANCE_NAME")) { // tests and experiments must never talk to a window of the real session
        return qEnvironmentVariable("GALGAL_INSTANCE_NAME");
    }
    // the runtime directory belongs to the user alone; a name in the shared /tmp could be taken over by anybody
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty()) {
        return runtime + QStringLiteral("/galgal-linux.sock");
    }
    return QStringLiteral("galgal-linux-%1").arg(getuid());
}

bool SingleInstance::listen()
{
    QLocalSocket probe;
    probe.connectToServer(m_name);
    if (probe.waitForConnected(300)) {
        probe.abort();
        return false; // somebody answers: that instance is alive
    }
    QLocalServer::removeServer(m_name); // nobody answers: a stale file of a crashed instance is replaced
    return m_server.listen(m_name);
}

bool SingleInstance::sendToRunning(const QString &name, const QStringList &paths)
{
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(500)) {
        return false;
    }
    socket.write(QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact));
    socket.waitForBytesWritten(2000);
    socket.disconnectFromServer();
    if (socket.state() != QLocalSocket::UnconnectedState) {
        socket.waitForDisconnected(1000);
    }
    return true;
}
