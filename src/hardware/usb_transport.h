#pragma once

#include "hardware/device_discovery.h"

#include <cstddef>
#include <cstdint>
#include <functional>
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

// Test-only simulated transport. When installed, UsbSession uses these
// callbacks instead of libusb after the hardware gate and VID/PID
// authorization checks have passed, so tests can exercise USB behavior and
// prove unauthorized devices never reach the transport. Passing nullptr
// restores the real libusb backend.
struct UsbTestTransport {
    std::function<OpenStatus(const UsbLocation &, uint8_t)> open;
    std::function<void()> close;
    std::function<bool(uint16_t, const uint8_t *, std::size_t)> sendFeatureReport;
    std::function<bool(uint16_t, uint8_t *, std::size_t, int)> getFeatureReport;
    std::function<InterruptStatus(uint8_t, uint8_t *, int, int, int &)> readInterrupt;
};

void setUsbTestTransportForTests(std::shared_ptr<UsbTestTransport> transport);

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
    uint16_t productId() const { return productId_; }

    // Sends one SET_FEATURE control transfer without waiting for an ACK.
    bool sendFeatureReport(uint16_t reportId, const uint8_t *data, std::size_t length);

    // Reads a feature report with GET_FEATURE; succeeds only when the full
    // requested length was returned.
    bool getFeatureReport(uint16_t reportId, uint8_t *buffer, std::size_t length,
                          int timeoutMs);

    InterruptStatus readInterrupt(uint8_t endpoint, uint8_t *buffer, int capacity,
                                  int timeoutMs, int &bytesRead);

private:
    uint16_t productId_ = 0;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace r1::hardware
