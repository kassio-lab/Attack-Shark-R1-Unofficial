#pragma once

#include "core/device_settings.h"

#include <QString>

namespace r1::core {

struct AppPreferences {
    QString devicePath;
    bool allDevices = false;
    bool minimizeToTray = false;
};

// Persists application state with the same QSettings organization, file and
// key names used by earlier versions so existing user configurations keep
// working across upgrades.
class SettingsStore
{
public:
    DeviceSettings loadDeviceSettings() const;
    void saveDeviceSettings(const DeviceSettings &settings) const;

    AppPreferences loadPreferences() const;
    void savePreferences(const AppPreferences &preferences) const;

    int lastKnownBatteryPercent() const;
    void setLastKnownBatteryPercent(int percent) const;
};

} // namespace r1::core
