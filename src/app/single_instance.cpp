#include "app/single_instance.h"

#include <QLocalServer>
#include <QLocalSocket>

#include <utility>

namespace r1::app {

SingleInstance::SingleInstance(QString channelName, QObject *parent)
    : QObject(parent)
    , channelName_(std::move(channelName))
{
}

bool SingleInstance::notifyRunningInstance(int connectTimeoutMs)
{
    QLocalSocket socket;
    socket.connectToServer(channelName_);
    if (!socket.waitForConnected(connectTimeoutMs))
        return false;
    socket.write("show");
    socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return true;
}

bool SingleInstance::listen(const std::function<void()> &onActivate)
{
    QLocalServer::removeServer(channelName_);
    server_ = new QLocalServer(this);
    if (!server_->listen(channelName_))
        return false;

    connect(server_, &QLocalServer::newConnection, this, [this, onActivate]() {
        while (QLocalSocket *socket = server_->nextPendingConnection()) {
            socket->readAll();
            socket->disconnectFromServer();
            socket->deleteLater();
        }
        if (onActivate)
            onActivate();
    });
    return true;
}

} // namespace r1::app
