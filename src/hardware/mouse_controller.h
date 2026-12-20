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
};

// How long a caller is willing to wait for another process to release the USB
// interface before giving up with ApplyResult::DeviceBusy.
//
// The GUI calls this from the window thread, so its wait must stay short enough
// that a click never freezes the interface; the headless helper has no UI and
// can afford to wait for a GUI background read to finish.
constexpr int kGuiApplyWaitMs = 2000;
constexpr int kHeadlessApplyWaitMs = 9000;

ApplyResult applySettings(const QString &devnode, const core::DeviceSettings &settings,
                          int crossProcessWaitMs = kGuiApplyWaitMs);
protocol::BatteryReading readBattery(const QString &devnode);
QString describeApplyResult(ApplyResult result);

} // namespace r1::hardware
