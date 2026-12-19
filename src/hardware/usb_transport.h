#pragma once

#include "hardware/device_discovery.h"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace r1::hardware {

enum class OpenStatus {
    Ok,
    BackendUnavailable,
    DeviceUnavailable,
    InterfaceUnavailable,
};

enum class InterruptStatus {
    Data,
    Timeout,
    Error,
};

// Small RAII wrapper around a libusb device session. It owns the libusb
// context, the opened device handle, the claimed interface and kernel-driver
// detach/reattach state.
class UsbSession
{
public:
    UsbSession();
    ~UsbSession();

    UsbSession(const UsbSession &) = delete;
    UsbSession &operator=(const UsbSession &) = delete;

    OpenStatus open(const UsbLocation &location, uint8_t interfaceNumber);
    void close();
    bool isOpen() const;

    bool sendFeatureReport(uint16_t reportId, const uint8_t *data, std::size_t length);
    InterruptStatus readInterrupt(uint8_t endpoint, uint8_t *buffer, int capacity,
                                  int timeoutMs, int &bytesRead);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace r1::hardware
