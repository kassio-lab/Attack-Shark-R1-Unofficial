#pragma once

#include "core/device_settings.h"
#include "hardware/protocol.h"

#include <QString>

#include <optional>

namespace r1::hardware {

enum class ApplyResult {
    Ok = 0,
    InvalidSettings = -1,
    BackendInitializationFailed = -2,
    DeviceResolutionFailed = -3,
    DeviceBusy = -4,
    TransferFailed = -5,
    DeviceRejected = -6,
    AcknowledgmentTimeout = -7,
    ReadbackFailed = -8,
    VerificationFailed = -9,
    // A write session failed part-way and the previous settings were restored,
    // so the mouse is left exactly as it was before the attempt.
    RolledBack = -10,
    // A write session failed part-way and restoring the previous settings also
    // failed; the device may be in a mixed state.
    RollbackFailed = -11,
    // The device node does not belong to a supported Attack Shark product
    // (1d57:fa60/fa61/fa55). Nothing was opened, read or written.
    UnsupportedDevice = -12,
    DeviceStateChanged = -13,
    SnapshotFormatInvalid = -14,
    VerificationReadFailed = -15,
};

// How long a caller is willing to wait for another process to release the USB
// interface before giving up with ApplyResult::DeviceBusy.
//
// kGuiApplyWaitMs is the conservative default for callers that must stay
// short (for example a caller on a UI thread); this application's GUI runs
// Apply on a worker thread and uses kHeadlessApplyWaitMs, matching the
// headless helper so either can wait for the other's battery read.
constexpr int kGuiApplyWaitMs = 2000;
constexpr int kHeadlessApplyWaitMs = 9000;

ApplyResult applySettings(const QString &devnode, const core::DeviceSettings &settings,
                          int crossProcessWaitMs = kGuiApplyWaitMs,
                          const core::DeviceSettings *expectedState = nullptr);
protocol::BatteryReading readBattery(const QString &devnode);
QString describeApplyResult(ApplyResult result);

// Settings read back from the mouse's Feature Reports through the same 0xA0
// permission handshake used for verification. `settings` always holds a value
// for every field; fields whose stored firmware value has no UI representation
// are reported through the extra members so the caller does not silently
// rewrite them on the next Apply.
struct DeviceSnapshot {
    core::DeviceSettings settings;
    int storedColorModeNibble = 0;
    // False when the firmware lighting mode is one of Static/StaticDpi/
    // BreathingDpi, which have no entry in this UI; settings.colorMode keeps
    // the Disabled default, settings.preservedColorModeNibble holds the raw
    // nibble, and it must not be treated as the stored mode.
    bool colorModeRepresentable = false;
};

// Decode the three raw read-back reports into a snapshot without touching
// USB. Returns std::nullopt when any report is malformed, activeStage is
// outside 1..6, or a DPI stage register is unrecognized. Unrepresentable
// lighting modes and odd half-minute sleep values are preserved in the
// DeviceSettings raw-value fields instead of being flattened.
std::optional<DeviceSnapshot> decodeDeviceSnapshot(
    const std::vector<uint8_t> &pollingReport,
    const std::vector<uint8_t> &configReport,
    const std::vector<uint8_t> &dpiReport);

enum class ReadStatus {
    Ok,
    UnsupportedDevice,
    DeviceResolutionFailed,
    Busy,
    DeviceUnavailable,
    TransferFailed,
    InvalidResponse,
};

struct ReadResult {
    ReadStatus status = ReadStatus::InvalidResponse;
    std::optional<DeviceSnapshot> snapshot;

    bool ok() const { return status == ReadStatus::Ok && snapshot.has_value(); }
};

// Reads the current settings from the device (polling rate, lighting/debounce
// configuration and DPI/sensor report) through the Report 0xA0 handshake. The
// handshake starts with a SET_FEATURE(0xA0) query-preparation report and then
// uses GET_FEATURE; it does not send any setting report or change stored
// configuration. Returns a ReadResult whose status distinguishes a busy device
// from an unreachable or sleeping one and from malformed reports.
ReadResult readSettings(const QString &devnode);

// True only for ApplyResult::Ok. Callers persist hardware settings from this
// predicate alone, so a rolled-back or partially applied session is never
// stored as if the mouse had accepted it.
constexpr bool applySucceeded(ApplyResult result)
{
    return result == ApplyResult::Ok;
}

} // namespace r1::hardware
