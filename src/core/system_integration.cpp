#include "core/system_integration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace r1::system {

QString autostartEntryPath()
{
    const QString configHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return configHome + QStringLiteral("/autostart/attackshark-r1-unofficial.desktop");
}

bool isAutostartEnabled()
{
    return QFile::exists(autostartEntryPath());
}

bool setAutostartEnabled(bool enabled, const QString &executablePath)
{
    const QString path = autostartEntryPath();
    if (!enabled)
        return !QFile::exists(path) || QFile::remove(path);

    const QString directory = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(directory))
        return false;

    const QString exec = executablePath.isEmpty() ? QCoreApplication::applicationFilePath()
                                                  : executablePath;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
        return false;

    const QString content =
        QStringLiteral("[Desktop Entry]\n"
                       "Type=Application\n"
                       "Name=Attack Shark R1 Unofficial\n"
                       "Exec=%1\n"
                       "Terminal=false\n"
                       "Hidden=false\n"
                       "X-GNOME-Autostart-enabled=true\n")
            .arg(exec);
    const QByteArray bytes = content.toUtf8();
    return file.write(bytes) == bytes.size();
}

} // namespace r1::system
