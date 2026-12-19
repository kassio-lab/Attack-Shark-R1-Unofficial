#pragma once

#include "core/device_settings.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace r1::hardware::protocol {

constexpr uint16_t kAttackSharkVendorId = 0x1d57;
constexpr uint16_t kPidWireless = 0xfa60;
constexpr uint16_t kPidWired = 0xfa61;
constexpr uint16_t kPidWiredLegacy = 0xfa55;

constexpr uint8_t kControlInterface = 2;
constexpr uint8_t kBatteryEndpoint = 0x83;

constexpr uint16_t kReportIdPolling = 0x0306;
constexpr uint16_t kReportIdConfig = 0x0305;
constexpr uint16_t kReportIdDpi = 0x0304;

constexpr int kReportTimeoutMs = 500;
constexpr int kReportRetries = 5;
constexpr int kRetryDelayMs = 100;
constexpr int kCommandSpacingMs = 300;

constexpr int kBatteryPacketSize = 64;
constexpr int kBatteryMinPacketLength = 5;
constexpr int kBatteryMaxAttempts = 16;
constexpr int kBatteryTransferTimeoutMs = 500;
constexpr int kBatteryRequiredFrames = 2;

struct BatteryReading {
    bool available = false;
    bool charging = false;
    int percent = -1;
};

bool isWiredProduct(uint16_t productId);

// Reports are returned as exact-length byte vectors ready to pass to the
// transport layer.
std::vector<uint8_t> buildPollingReport(int pollingRateIndex);
std::vector<uint8_t> buildConfigReport(int colorMode, int sleepMinutes,
                                       int deepSleepMinutes, int keyResponseMs,
                                       bool wired);
std::vector<uint8_t> buildDpiReport(const core::DeviceSettings &settings, bool wired);

// Convert a DPI value to the hardware step byte using the documented step
// curve. Returns 0 for values above the hardware maximum.
uint8_t encodeDpi(int dpi);

// Decode a received battery frame. Returns std::nullopt for frames that do not
// carry battery information so callers can keep listening.
std::optional<BatteryReading> decodeBatteryFrame(const uint8_t *bytes, int length);

} // namespace r1::hardware::protocol
