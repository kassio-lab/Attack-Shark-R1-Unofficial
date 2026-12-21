#include "cli/cli_support.h"

namespace r1::cli {

QString missingDeviceMessage()
{
    return QStringLiteral(
        "No Attack Shark mouse found (expected USB IDs 1d57:fa60, 1d57:fa61 "
        "or 1d57:fa55).");
}

QString unauthorizedDeviceMessage(const QString &devicePath)
{
    return QStringLiteral(
        "Refusing to write to %1: it is not a supported Attack Shark device "
        "(1d57:fa60, 1d57:fa61 or 1d57:fa55).").arg(devicePath);
}

bool isAuthorizedDevicePath(
    const QString &devicePath,
    const QList<hardware::InputDeviceInfo> &candidates)
{
    for (const hardware::InputDeviceInfo &candidate : candidates) {
        if (candidate.devnode == devicePath
            && hardware::isAuthorizedDevice(candidate)) {
            return true;
        }
    }
    return false;
}

} // namespace r1::cli
