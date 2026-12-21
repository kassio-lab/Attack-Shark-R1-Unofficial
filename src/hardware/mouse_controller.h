#pragma once

#include "core/device_settings.h"
#include "hardware/protocol.h"

#include <QString>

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
                          int crossProcessWaitMs = kGuiApplyWaitMs);
protocol::BatteryReading readBattery(const QString &devnode);
QString describeApplyResult(ApplyResult result);

} // namespace r1::hardware
