#pragma once

#include <array>

namespace r1::core {

struct DeviceSettings {
    static constexpr int kDpiStageCount = 6;

    int pollingRate = 0;          // 0 = 125 Hz, 1 = 250 Hz, 2 = 500 Hz, 3 = 1000 Hz
    int keyResponseMs = 4;        // 4..50, even
    bool angleSnap = true;
    bool rippleControl = true;
    int sleepMinutes = 1;         // 1..30 (whole minutes shown by the UI)
    // Raw firmware sleep value in half-minutes when the stored value has no
    // whole-minute UI entry (an odd value). -1 means "not preserving a raw
    // value"; otherwise 1..60 and it is sent verbatim until the user edits
    // the sleep control.
    int preservedSleepHalfMinutes = -1;
    int deepSleepMinutes = 5;     // 1..60
    int colorMode = 0;            // 0 = Disabled, 1 = Breathing, 2 = Neon, 3 = Color Breathing
    // Raw firmware lighting nibble (0..6) when the stored mode has no entry in
    // this UI (Static, StaticDpi, BreathingDpi). -1 means the UI colorMode is
    // authoritative; otherwise the nibble is preserved and written unchanged
    // until the user explicitly selects a representable mode.
    int preservedColorModeNibble = -1;
    std::array<int, kDpiStageCount> dpiStages{800, 1200, 2400, 3200, 5000, 22000};
    int activeStage = 2;          // 1..6
};

constexpr int kMinKeyResponseMs = 4;
constexpr int kMaxKeyResponseMs = 50;
constexpr int kMinSleepMinutes = 1;
constexpr int kMaxSleepMinutes = 30;
constexpr int kMinDeepSleepMinutes = 1;
// The firmware stores deep sleep up to 60 minutes; the UI exposes the same
// full range so a read value is never clamped to a different value.
constexpr int kMaxDeepSleepMinutes = 60;
constexpr int kMaxProtocolDeepSleepMinutes = 60;
constexpr int kMinDpi = 50;
constexpr int kMaxDpi = 22000;
// 310 distinct register/flag combinations in the current codec.
constexpr int kMaxLowResolutionDpi = 10000;
constexpr int kMaxMediumResolutionDpi = 20000;
constexpr int kLowResolutionDpiStep = 50;
constexpr int kHighResolutionDpiStep = 100;
constexpr int kExtendedDpiStep = 200;
constexpr int dpiStepAbove(int dpi)
{
    return dpi < kMaxLowResolutionDpi ? kLowResolutionDpiStep
         : dpi < kMaxMediumResolutionDpi ? kHighResolutionDpiStep : kExtendedDpiStep;
}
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

// Largest distinct setting at or below `dpi`. Values below the minimum or
// above the maximum are clamped into the supported range first, so the result
// is always in [kMinDpi, kMaxDpi].
int snapDpiToSupportedGrid(int dpi);

// Validate values before encoding a hardware report. The UI and CLI accept the
// full deep-sleep range understood by the protocol (1..60), so a read-back value
// is never clamped to a different value before it is saved or applied.
bool isProtocolValid(const DeviceSettings &settings);

} // namespace r1::core
