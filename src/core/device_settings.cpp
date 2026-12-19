#include "core/device_settings.h"

#include <algorithm>

namespace r1::core {

namespace {
int clampInt(int value, int minimum, int maximum)
{
    return std::clamp(value, minimum, maximum);
}
} // namespace

DeviceSettings sanitized(DeviceSettings settings)
{
    settings.pollingRate = clampInt(settings.pollingRate, kMinPollingRateIndex,
                                    kMaxPollingRateIndex);
    settings.colorMode = clampInt(settings.colorMode, kMinColorMode, kMaxColorMode);
    settings.keyResponseMs = clampInt(settings.keyResponseMs, kMinKeyResponseMs,
                                      kMaxKeyResponseMs);
    if (settings.keyResponseMs % 2 != 0)
        ++settings.keyResponseMs;
    settings.sleepMinutes = clampInt(settings.sleepMinutes, kMinSleepMinutes,
                                     kMaxSleepMinutes);
    settings.deepSleepMinutes = clampInt(settings.deepSleepMinutes, kMinDeepSleepMinutes,
                                         kMaxDeepSleepMinutes);
    settings.activeStage = clampInt(settings.activeStage, kMinDpiStage, kMaxDpiStage);
    for (int &dpi : settings.dpiStages)
        dpi = clampInt(dpi, kMinDpi, kMaxDpi);
    return settings;
}

bool isProtocolValid(const DeviceSettings &settings)
{
    if (settings.pollingRate < kMinPollingRateIndex
        || settings.pollingRate > kMaxPollingRateIndex) {
        return false;
    }
    if (settings.colorMode < kMinColorMode || settings.colorMode > kMaxColorMode)
        return false;
    if (settings.sleepMinutes < kMinSleepMinutes || settings.sleepMinutes > kMaxSleepMinutes)
        return false;
    if (settings.deepSleepMinutes < kMinDeepSleepMinutes
        || settings.deepSleepMinutes > kMaxProtocolDeepSleepMinutes) {
        return false;
    }
    if (settings.keyResponseMs < kMinKeyResponseMs
        || settings.keyResponseMs > kMaxKeyResponseMs
        || settings.keyResponseMs % 2 != 0) {
        return false;
    }
    if (settings.activeStage < kMinDpiStage || settings.activeStage > kMaxDpiStage)
        return false;
    for (int dpi : settings.dpiStages) {
        if (dpi < kMinDpi || dpi > kMaxDpi)
            return false;
    }
    return true;
}

} // namespace r1::core
