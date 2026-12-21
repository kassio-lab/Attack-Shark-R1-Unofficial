#pragma once

#include "hardware/device_discovery.h"

#include <QList>
#include <QString>

namespace r1::cli {

// Message shown when discovery finds no supported Attack Shark node.
QString missingDeviceMessage();

// Message shown when the selected node is not an authorized Attack Shark
// device, so the helper refuses to write to it.
QString unauthorizedDeviceMessage(const QString &devicePath);

// Final guard used by the headless helper: the chosen node must appear in the
// discovery result and pass the shared authorization table. Kept as a pure
// function so r1.authorization can test the exact CLI decision without udev or
// USB access.
bool isAuthorizedDevicePath(
    const QString &devicePath,
    const QList<hardware::InputDeviceInfo> &candidates);

} // namespace r1::cli
