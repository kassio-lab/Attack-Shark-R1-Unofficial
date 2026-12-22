#pragma once

#include "core/device_settings.h"

#include <array>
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
constexpr uint8_t kInterruptEndpoint = 0x83;

constexpr uint16_t kReportIdPolling = 0x0306;
constexpr uint16_t kReportIdConfig = 0x0305;
constexpr uint16_t kReportIdDpi = 0x0304;
constexpr uint16_t kReportIdSync = 0x030C;
constexpr uint16_t kReportIdQueryPrep = 0x03A0;

constexpr int kReportTimeoutMs = 500;

// Wired feature writes have no asynchronous acknowledgment frame; the
// reference driver waits 200 ms after each accepted transfer so the firmware
// can commit the command before the host closes the interface.
constexpr int kWiredWriteAttempts = 5;
constexpr int kWiredWriteDelayMs = 200;

// Wireless writes must be followed by an interrupt-IN Report 0x03 frame
// `03 10 50 <status> <report_id>`. The firmware acknowledges roughly 30-210 ms
// after the control transfer, so each attempt waits up to 400 ms and is
// retried a bounded number of times.
constexpr int kWirelessAckAttempts = 5;
constexpr int kWirelessAckTimeoutMs = 400;
constexpr int kWirelessRetryDelayMs = 100;
constexpr int kStaleFrameDrainLimit = 16;

constexpr int kBatteryPacketSize = 64;
constexpr int kBatteryMinPacketLength = 5;
constexpr int kBatteryMaxAttempts = 16;
constexpr int kBatteryTransferTimeoutMs = 500;
constexpr int kBatteryRequiredFrames = 2;

struct WriteAck {
    uint8_t reportId = 0;
    bool success = false;
};

enum class BatteryStatus { Unavailable, Wired, Busy, Error, Timeout, InvalidFrame, Live };

struct BatteryReading {
    bool available = false;
    bool charging = false;
    int percent = -1;
    BatteryStatus status = BatteryStatus::Unavailable;
    bool chargeKnown = false;
    int64_t receivedMs = 0;
    std::array<uint8_t, 5> frame{};
};

// Fields read back from Feature Report 0x05. The firmware stores a lighting
// mode nibble in the range 0..6 (Off, Static, Breathing, Neon, Color Breathing,
// StaticDpi, BreathingDpi). `colorModeNibble` is that raw value; `colorMode` is
// the matching UI index (0 Disabled, 1 Breathing, 2 Neon, 3 Color Breathing) or
// -1 when the firmware mode has no UI entry. Verification compares the raw
// nibble so a device left in Static/StaticDpi by another tool still verifies.
struct ConfigReportState {
    int colorMode = 0;
    int colorModeNibble = 0;
    int sleepHalfMinutes = 0;
    int deepSleepMinutes = 0;
    int keyResponseMs = 0;
};

// Raw sensor fields read back from Feature Report 0x04 for verification.
struct DpiReportState {
    bool angleSnap = false;
    bool rippleControl = false;
    uint8_t enabledMask = 0;
    uint8_t over12kMask = 0;
    std::array<uint8_t, 6> stageRegisters{};
    std::array<bool, 6> stageMid{};
    std::array<bool, 6> stageOver12k{};
    uint8_t activeStage = 0;
};

bool isWiredProduct(uint16_t productId);

// Reports are returned as exact-length byte vectors ready to pass to the
// transport layer.
std::vector<uint8_t> buildPollingReport(int pollingRateIndex);
std::vector<uint8_t> buildConfigReport(int colorMode, int sleepMinutes,
                                       int deepSleepMinutes, int keyResponseMs,
                                       bool wired);
// Build Report 0x05 from a full DeviceSettings, honouring preserved raw
// lighting/sleep values so applying another setting does not overwrite them.
std::vector<uint8_t> buildConfigReport(const core::DeviceSettings &settings,
                                       bool wired);

// Build Report 0x05 from a raw snapshot read from the firmware. Only fields
// whose semantics are known are changed: the lighting mode nibble in byte 3,
// deep sleep in bytes 4..5, sleep half-minutes in byte 9 and key response in
// byte 10; the checksum in bytes 11..12 is recalculated. Every other byte
// (including bytes 6..8, low nibbles and trailing bytes) is preserved verbatim
// from the snapshot. Returns an empty vector when the snapshot does not decode
// as a valid report for the requested wire format, so callers can refuse the
// operation instead of guessing unknown fields.
std::vector<uint8_t> buildConfigReportFromRaw(
    const std::vector<uint8_t> &rawSnapshot,
    const core::DeviceSettings &settings, bool wired);

// Firmware lighting-mode nibble (`0..6`) written for a UI color mode index.
uint8_t colorModeNibble(int colorMode);
// Effective values sent in Report 0x05: the preserved raw value when present,
// otherwise the representable DeviceSettings field.
int effectiveColorModeNibble(const core::DeviceSettings &settings);
int effectiveSleepHalfMinutes(const core::DeviceSettings &settings);
std::vector<uint8_t> buildDpiReport(const core::DeviceSettings &settings, bool wired);

// Report 0x0C sync preamble sent before a full settings update.
std::vector<uint8_t> buildSyncPreambleReport(bool wired);

// Convert a DPI value to the hardware step byte using the documented step
// curve. The value is first snapped to the distinct settings, so off-grid values encode exactly
// like their snapped value. Returns 0 for values above the hardware maximum.
uint8_t encodeDpi(int dpi);

// Inverse of encodeDpi(): returns the grid DPI value represented by a stage
// register byte together with that stage's mid-range and over-12k flag bits.
// Returns 0 when no grid value matches.
int decodeDpi(uint8_t registerByte, bool stageMid, bool stageOver12k);

// Decode a received battery frame. Returns std::nullopt for frames that do not
// carry battery information so callers can keep listening.
std::optional<BatteryReading> decodeBatteryFrame(const uint8_t *bytes, int length);

// Decode the asynchronous write acknowledgment `03 10 50 <status> <report_id>`.
// Only tag 0x10 is emitted by the R1 2.4 GHz receiver; tag 0x55 is accepted for
// compatibility with the X11 protocol documentation. Status 0 is success and
// any non-zero value is a firmware rejection.
std::optional<WriteAck> decodeWriteAckFrame(const uint8_t *bytes, int length);

// Build the 8-byte Report 0xA0 read-permission request used before reading a
// firmware feature report with GET_FEATURE.
std::array<uint8_t, 8> buildQueryPrepReport(uint8_t targetReportId,
                                            uint8_t targetLength,
                                            uint8_t argument = 0);

// Check the 8-byte GET_FEATURE(0xA0) reply; `buf[1] == 1` grants one read.
bool parseQueryReady(const uint8_t *bytes, int length);

// Decode Feature Reports for read-back verification. Each verifies the report
// header and 16-bit checksum and returns std::nullopt for malformed data.
std::optional<int> decodePollingReport(const uint8_t *bytes, int length);
std::optional<ConfigReportState> decodeConfigReport(const uint8_t *bytes, int length);
std::optional<DpiReportState> decodeDpiReport(const uint8_t *bytes, int length);

} // namespace r1::hardware::protocol
