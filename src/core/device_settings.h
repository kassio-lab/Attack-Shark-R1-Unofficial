#pragma once

#include <array>

namespace r1::core {

struct DeviceSettings {
    static constexpr int kDpiStageCount = 6;

    int pollingRate = 0;          // 0 = 125 Hz, 1 = 250 Hz, 2 = 500 Hz, 3 = 1000 Hz
    int keyResponseMs = 4;        // 4..50, even
    bool angleSnap = true;
    bool rippleControl = true;
    int sleepMinutes = 1;         // 1..30
    int deepSleepMinutes = 5;     // 1..40 (UI range)
    int colorMode = 0;            // 0 = Disabled, 1 = Breathing, 2 = Neon, 3 = Color Breathing
    std::array<int, kDpiStageCount> dpiStages{800, 1200, 2400, 3200, 5000, 22000};
    int activeStage = 2;          // 1..6
};

constexpr int kMinKeyResponseMs = 4;
constexpr int kMaxKeyResponseMs = 50;
constexpr int kMinSleepMinutes = 1;
constexpr int kMaxSleepMinutes = 30;
constexpr int kMinDeepSleepMinutes = 1;
constexpr int kMaxDeepSleepMinutes = 40;
constexpr int kMaxProtocolDeepSleepMinutes = 60;
constexpr int kMinDpi = 50;
constexpr int kMaxDpi = 22000;
// The sensor exposes 50 DPI steps up to 10000 and 100 DPI steps above it, which
// gives 320 representable values in total.
constexpr int kMaxLowResolutionDpi = 10000;
constexpr int kLowResolutionDpiStep = 50;
constexpr int kHighResolutionDpiStep = 100;
constexpr int kMinDpiStage = 1;
constexpr int kMaxDpiStage = 6;
constexpr int kMinPollingRateIndex = 0;
constexpr int kMaxPollingRateIndex = 3;
constexpr int kMinColorMode = 0;
constexpr int kMaxColorMode = 3;

// Clamp values into the ranges supported by the application UI and persistable
// configuration. Odd key-response values are rounded up to the next even value.
// DPI stages are also snapped to the sensor's step grid (see
// snapDpiToSupportedGrid), so the stored value is always exactly the value the
// mouse receives.
DeviceSettings sanitized(DeviceSettings settings);

// Largest value on the sensor step grid that is not above `dpi`: multiples of
// 50 up to 10000 and multiples of 100 above it. Values below the minimum or
// above the maximum are clamped into the supported range first, so the result
// is always in [kMinDpi, kMaxDpi].
int snapDpiToSupportedGrid(int dpi);

// Validate values before encoding a hardware report. This accepts the full
// deep-sleep range understood by the protocol (1..60), matching the previous
// behavior of the controller API, while UI/CLI inputs remain sanitized to 1..40.
bool isProtocolValid(const DeviceSettings &settings);

} // namespace r1::core
