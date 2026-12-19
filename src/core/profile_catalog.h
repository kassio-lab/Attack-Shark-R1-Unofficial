#pragma once

#include "core/device_settings.h"

#include <QList>
#include <QString>

namespace r1::core {

struct BuiltInProfile {
    QString name;
    int pollingRate;
    int keyResponseMs;
    bool angleSnap;
    bool rippleControl;
    int colorMode;
    int sleepMinutes;
    int deepSleepMinutes;
};

QList<BuiltInProfile> builtInProfiles();
const BuiltInProfile *findBuiltInProfile(const QString &name);

// Overlay profile fields onto existing settings, preserving DPI stages and the
// active DPI stage (matching the behavior of the profile Apply action).
DeviceSettings applyProfile(const DeviceSettings &base, const BuiltInProfile &profile);

} // namespace r1::core
