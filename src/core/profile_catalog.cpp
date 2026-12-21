#include "core/profile_catalog.h"

namespace r1::core {

QList<BuiltInProfile> builtInProfiles()
{
    return {
        {QStringLiteral("Default"),     0,  4, true,  true,  0,  1,  5},
        {QStringLiteral("Efficiency"),  0, 10, false, false, 0,  1,  5},
        {QStringLiteral("Workstation"), 2,  8, true,  true,  0,  5, 15},
        {QStringLiteral("Performance"), 3,  4, true,  true,  0, 10, 30},
    };
}

const BuiltInProfile *findBuiltInProfile(const QString &name)
{
    static const QList<BuiltInProfile> profiles = builtInProfiles();
    for (const BuiltInProfile &profile : profiles) {
        if (profile.name == name)
            return &profile;
    }
    return nullptr;
}

DeviceSettings applyProfile(const DeviceSettings &base, const BuiltInProfile &profile)
{
    DeviceSettings updated = base;
    updated.pollingRate = profile.pollingRate;
    updated.keyResponseMs = profile.keyResponseMs;
    updated.angleSnap = profile.angleSnap;
    updated.rippleControl = profile.rippleControl;
    updated.colorMode = profile.colorMode;
    // A profile explicitly chooses the lighting mode and sleep timers, so any
    // raw firmware value preserved from a read is replaced by the profile's
    // representable choices.
    updated.preservedColorModeNibble = -1;
    updated.sleepMinutes = profile.sleepMinutes;
    updated.preservedSleepHalfMinutes = -1;
    updated.deepSleepMinutes = profile.deepSleepMinutes;
    return updated;
}

} // namespace r1::core
