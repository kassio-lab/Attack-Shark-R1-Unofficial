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
    TransferFailed = -5,
};

ApplyResult applySettings(const QString &devnode, const core::DeviceSettings &settings);
protocol::BatteryReading readBattery(const QString &devnode);
QString describeApplyResult(ApplyResult result);

} // namespace r1::hardware
