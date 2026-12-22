#pragma once

#include <QList>
#include <QString>

#include <cstdint>
#include <functional>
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

// Which input nodes may be reported as a mouse.
enum class InputNodeKind {
    // Legacy /dev/input/mouseN nodes only. These are the canonical mouse nodes
    // on virtually every distribution.
    MouseNodesOnly,
    // Also accept /dev/input/eventN nodes that udev tags with ID_INPUT_MOUSE.
    // Used as a fallback when the kernel exposes no mouseN node at all, for
    // example when CONFIG_INPUT_MOUSEDEV is disabled or a udev rule hides it.
    IncludeEventNodes,
};

// Enumerates Linux input devices through libudev. When allDevices is false,
// only mouse nodes belonging to Attack Shark (VID 0x1d57) are returned, using
// MouseNodesOnly first and falling back to IncludeEventNodes when nothing was
// found.
QList<InputDeviceInfo> enumerateInputDevices(
    bool allDevices, InputNodeKind nodeKind = InputNodeKind::MouseNodesOnly);

// Returns the preferred Attack Shark mouse input node: wired when present,
// otherwise wireless. Returns an empty string when no device is found. The
// default overload falls back to event nodes when no mouse node exists.
QString findPreferredAttackSharkDevice(
    InputNodeKind nodeKind = InputNodeKind::MouseNodesOnly);

// Resolves an input device node to its parent USB device address.
std::optional<UsbLocation> resolveUsbLocation(const QString &devnode);

// Test-only seam: replaces the libudev resolution used by the hardware entry
// points so authorization can be tested with simulated device locations
// without the process-wide hardware gate and without touching /dev/input.
// Passing an empty function restores the real resolver. The hardware gate
// (R1_TEST_DISABLE_HARDWARE) still wins when it is active.
using UsbLocationResolverForTests =
    std::function<std::optional<UsbLocation>(const QString &)>;
void setUsbLocationResolverForTests(UsbLocationResolverForTests resolver);

bool isAttackSharkVendor(uint16_t vendorId);

// Product IDs the firmware protocol in this project is known to speak:
// 1d57:fa60 (2.4 GHz receiver), 1d57:fa61 (wired) and 1d57:fa55 (wired,
// legacy). Anything else is refused before a USB handle is even opened.
bool isSupportedProduct(uint16_t productId);

// True only for a device this project may write to: Attack Shark vendor and a
// supported product ID. Every USB entry point checks this, because "Show All"
// lets the user point the UI at any mouse on the system.
bool isAuthorizedDevice(const UsbLocation &location);
bool isAuthorizedDevice(const InputDeviceInfo &device);

} // namespace r1::hardware
