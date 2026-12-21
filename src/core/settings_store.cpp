#include "core/settings_store.h"

#include <QSettings>
#include <QStringList>

#include <algorithm>

namespace r1::core {

namespace {

QSettings openSettings()
{
    return QSettings(QStringLiteral("AttackSharkR1Unofficial"), QStringLiteral("app"));
}

constexpr int kDefaultDpiStages[DeviceSettings::kDpiStageCount] = {
    800, 1200, 2400, 3200, 5000, 22000
};

} // namespace

DeviceSettings SettingsStore::loadDeviceSettings() const
{
    QSettings settings = openSettings();
    DeviceSettings loaded;

    loaded.colorMode = std::clamp(settings.value(QStringLiteral("colorMode"), 0).toInt(),
                                  kMinColorMode, kMaxColorMode);
    loaded.preservedColorModeNibble =
        settings.value(QStringLiteral("preservedColorModeNibble"), -1).toInt();
    if (loaded.preservedColorModeNibble < 0 || loaded.preservedColorModeNibble > 6)
        loaded.preservedColorModeNibble = -1;
    loaded.pollingRate = std::clamp(settings.value(QStringLiteral("pollingRate"), 0).toInt(),
                                    kMinPollingRateIndex, kMaxPollingRateIndex);
    loaded.angleSnap = settings.value(QStringLiteral("angleSnap"), true).toBool();
    loaded.rippleControl = settings.value(QStringLiteral("rippleControl"), true).toBool();
    loaded.sleepMinutes = std::clamp(settings.value(QStringLiteral("sleepTime"), 1).toInt(),
                                     kMinSleepMinutes, kMaxSleepMinutes);
    loaded.preservedSleepHalfMinutes =
        settings.value(QStringLiteral("preservedSleepHalfMinutes"), -1).toInt();
    if (loaded.preservedSleepHalfMinutes < 1
        || loaded.preservedSleepHalfMinutes > kMaxSleepMinutes * 2) {
        loaded.preservedSleepHalfMinutes = -1;
    }
    loaded.deepSleepMinutes = std::clamp(
        settings.value(QStringLiteral("deepSleepTime"), 5).toInt(),
        kMinDeepSleepMinutes, kMaxDeepSleepMinutes);
    loaded.keyResponseMs = std::clamp(settings.value(QStringLiteral("keyRespTime"), 4).toInt(),
                                      kMinKeyResponseMs, kMaxKeyResponseMs);
    if (loaded.keyResponseMs % 2 != 0)
        ++loaded.keyResponseMs;
    loaded.keyResponseMs = std::clamp(loaded.keyResponseMs, kMinKeyResponseMs,
                                      kMaxKeyResponseMs);

    const QStringList storedDpi = settings.value(QStringLiteral("dpiValues")).toStringList();
    for (int i = 0; i < DeviceSettings::kDpiStageCount; ++i) {
        int value = kDefaultDpiStages[i];
        if (i < storedDpi.size()) {
            bool parsed = false;
            const int candidate = storedDpi[i].toInt(&parsed);
            if (parsed)
                value = snapDpiToSupportedGrid(candidate);
        }
        loaded.dpiStages[i] = value;
    }
    loaded.activeStage = std::clamp(settings.value(QStringLiteral("dpiActive"), 2).toInt(),
                                    kMinDpiStage, kMaxDpiStage);
    return loaded;
}

void SettingsStore::saveDeviceSettings(const DeviceSettings &settings) const
{
    QSettings store = openSettings();
    store.setValue(QStringLiteral("colorMode"), settings.colorMode);
    store.setValue(QStringLiteral("preservedColorModeNibble"),
                   settings.preservedColorModeNibble);
    store.setValue(QStringLiteral("pollingRate"), settings.pollingRate);
    store.setValue(QStringLiteral("angleSnap"), settings.angleSnap);
    store.setValue(QStringLiteral("rippleControl"), settings.rippleControl);
    store.setValue(QStringLiteral("sleepTime"), settings.sleepMinutes);
    store.setValue(QStringLiteral("preservedSleepHalfMinutes"),
                   settings.preservedSleepHalfMinutes);
    store.setValue(QStringLiteral("deepSleepTime"), settings.deepSleepMinutes);
    store.setValue(QStringLiteral("keyRespTime"), settings.keyResponseMs);

    QStringList dpiValues;
    for (int dpi : settings.dpiStages)
        dpiValues.append(QString::number(dpi));
    store.setValue(QStringLiteral("dpiValues"), dpiValues);
    store.setValue(QStringLiteral("dpiActive"), settings.activeStage);
    store.sync();
}

AppPreferences SettingsStore::loadPreferences() const
{
    QSettings settings = openSettings();
    AppPreferences preferences;
    preferences.devicePath = settings.value(QStringLiteral("devicePath")).toString();
    preferences.allDevices = settings.value(QStringLiteral("allDevices"), false).toBool();
    preferences.minimizeToTray = settings.value(QStringLiteral("minimizeToTray"), false).toBool();
    return preferences;
}

void SettingsStore::savePreferences(const AppPreferences &preferences) const
{
    QSettings settings = openSettings();
    if (!preferences.devicePath.isEmpty())
        settings.setValue(QStringLiteral("devicePath"), preferences.devicePath);
    settings.setValue(QStringLiteral("allDevices"), preferences.allDevices);
    settings.setValue(QStringLiteral("minimizeToTray"), preferences.minimizeToTray);
    settings.sync();
}

int SettingsStore::lastKnownBatteryPercent() const
{
    return openSettings().value(QStringLiteral("lastBatteryPercent"), -1).toInt();
}

void SettingsStore::setLastKnownBatteryPercent(int percent) const
{
    QSettings settings = openSettings();
    settings.setValue(QStringLiteral("lastBatteryPercent"), percent);
    settings.sync();
}

} // namespace r1::core
