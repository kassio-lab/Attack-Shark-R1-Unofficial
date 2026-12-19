#pragma once

#include <QObject>
#include <QString>

#include <functional>

class QLocalServer;

namespace r1::app {

// Coordinates a single GUI process through a local socket. A second launch
// asks the running instance to present its window and exits.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QString channelName, QObject *parent = nullptr);

    bool notifyRunningInstance(int connectTimeoutMs = 300);
    bool listen(const std::function<void()> &onActivate);

private:
    QString channelName_;
    QLocalServer *server_ = nullptr;
};

} // namespace r1::app
