#pragma once

#include <QList>
#include <QString>

#include <cstdint>
#include <optional>

namespace r1::hardware {

struct InputDeviceInfo {
    QString devnode;
    QString name;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
};

struct UsbLocation {
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint8_t bus = 0;
    uint8_t address = 0;
};

// Enumerates Linux input devices through libudev. When allDevices is false,
// only mouse event nodes belonging to Attack Shark (VID 0x1d57) are returned.
QList<InputDeviceInfo> enumerateInputDevices(bool allDevices);

// Returns the preferred Attack Shark mouse input node: wired when present,
// otherwise wireless. Returns an empty string when no device is found.
QString findPreferredAttackSharkDevice();

// Resolves an input device node to its parent USB device address.
std::optional<UsbLocation> resolveUsbLocation(const QString &devnode);

bool isAttackSharkVendor(uint16_t vendorId);

} // namespace r1::hardware
