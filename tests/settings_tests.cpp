#include "core/device_settings.h"
#include "core/profile_catalog.h"
#include "core/settings_store.h"
#include "core/system_integration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStringList>
#include <QTemporaryDir>

#include <cstdio>

namespace {

int failures = 0;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL: %s (line %d)\n", #condition, __LINE__); \
            ++failures; \
        } \
    } while (0)

void testSanitization()
{
    r1::core::DeviceSettings settings;
    settings.pollingRate = -5;
    settings.colorMode = 9;
    settings.keyResponseMs = 5;
    settings.sleepMinutes = 0;
    settings.deepSleepMinutes = 99;
    settings.activeStage = 0;
    settings.dpiStages = {-1, 49, 50, 22000, 22001, 30000};

    const r1::core::DeviceSettings clean = r1::core::sanitized(settings);
    CHECK(clean.pollingRate == 0);
    CHECK(clean.colorMode == 3);
    CHECK(clean.keyResponseMs == 6);
    CHECK(clean.sleepMinutes == 1);
    CHECK(clean.deepSleepMinutes == 40);
    CHECK(clean.activeStage == 1);
    CHECK(clean.dpiStages[0] == 50);
    CHECK(clean.dpiStages[1] == 50);
    CHECK(clean.dpiStages[2] == 50);
    CHECK(clean.dpiStages[3] == 22000);
    CHECK(clean.dpiStages[4] == 22000);
    CHECK(clean.dpiStages[5] == 22000);

    // Sanitizing snaps DPI onto the sensor step grid (downwards), so the value
    // stored and shown is always the value the mouse receives.
    settings.dpiStages = {51, 10049, 12001, 20150, 21999, 1234};
    const r1::core::DeviceSettings snapped = r1::core::sanitized(settings);
    CHECK(snapped.dpiStages[0] == 50);
    CHECK(snapped.dpiStages[1] == 10000);
    CHECK(snapped.dpiStages[2] == 12000);
    CHECK(snapped.dpiStages[3] == 20100);
    CHECK(snapped.dpiStages[4] == 21900);
    CHECK(snapped.dpiStages[5] == 1200);
    // Sanitizing is idempotent and keeps grid values untouched.
    CHECK(r1::core::sanitized(snapped).dpiStages == snapped.dpiStages);

    settings.keyResponseMs = 49;
    CHECK(r1::core::sanitized(settings).keyResponseMs == 50);
    settings.keyResponseMs = 51;
    CHECK(r1::core::sanitized(settings).keyResponseMs == 50);
}

void testProtocolValidation()
{
    r1::core::DeviceSettings settings;
    CHECK(r1::core::isProtocolValid(settings));

    settings.deepSleepMinutes = 60;
    CHECK(r1::core::isProtocolValid(settings));
    settings.deepSleepMinutes = 61;
    CHECK(!r1::core::isProtocolValid(settings));

    settings = r1::core::DeviceSettings{};
    settings.keyResponseMs = 5;
    CHECK(!r1::core::isProtocolValid(settings));

    settings = r1::core::DeviceSettings{};
    settings.dpiStages[3] = 22001;
    CHECK(!r1::core::isProtocolValid(settings));

    // Off-grid DPI cannot be represented by the firmware step byte, so the
    // protocol-level check rejects it instead of silently changing the value.
    settings = r1::core::DeviceSettings{};
    settings.dpiStages[3] = 12001;
    CHECK(!r1::core::isProtocolValid(settings));
    CHECK(r1::core::isProtocolValid(r1::core::sanitized(settings)));
}

void testProfiles()
{
    const QList<r1::core::BuiltInProfile> profiles = r1::core::builtInProfiles();
    CHECK(profiles.size() == 4);
    CHECK(profiles[0].name == QStringLiteral("Default"));
    CHECK(profiles[1].name == QStringLiteral("Efficiency"));
    CHECK(profiles[2].name == QStringLiteral("Workstation"));
    CHECK(profiles[3].name == QStringLiteral("Performance"));

    const r1::core::BuiltInProfile *performance =
        r1::core::findBuiltInProfile(QStringLiteral("Performance"));
    CHECK(performance != nullptr);
    if (!performance)
        return;
    CHECK(performance->pollingRate == 3);
    CHECK(performance->keyResponseMs == 4);
    CHECK(performance->sleepMinutes == 10);
    CHECK(performance->deepSleepMinutes == 30);

    r1::core::DeviceSettings base;
    base.dpiStages = {700, 900, 1100, 1300, 1500, 1700};
    base.activeStage = 4;
    const r1::core::DeviceSettings applied = r1::core::applyProfile(base, *performance);
    CHECK(applied.pollingRate == 3);
    CHECK(applied.keyResponseMs == 4);
    CHECK(applied.sleepMinutes == 10);
    CHECK(applied.deepSleepMinutes == 30);
    CHECK(applied.activeStage == 4);
    CHECK(applied.dpiStages == base.dpiStages);
}

void testPersistence()
{
    r1::core::SettingsStore store;
    r1::core::DeviceSettings settings;
    settings.pollingRate = 2;
    settings.keyResponseMs = 12;
    settings.angleSnap = false;
    settings.rippleControl = false;
    settings.sleepMinutes = 7;
    settings.deepSleepMinutes = 25;
    settings.colorMode = 3;
    settings.dpiStages = {1000, 1400, 1800, 2600, 6400, 16000};
    settings.activeStage = 5;
    store.saveDeviceSettings(settings);

    r1::core::AppPreferences preferences;
    preferences.devicePath = QStringLiteral("/dev/input/mouse-test");
    preferences.allDevices = true;
    preferences.minimizeToTray = true;
    store.savePreferences(preferences);
    store.setLastKnownBatteryPercent(87);

    const r1::core::SettingsStore reloadedStore;
    const r1::core::DeviceSettings reloaded = reloadedStore.loadDeviceSettings();
    CHECK(reloaded.pollingRate == settings.pollingRate);
    CHECK(reloaded.keyResponseMs == settings.keyResponseMs);
    CHECK(reloaded.angleSnap == settings.angleSnap);
    CHECK(reloaded.rippleControl == settings.rippleControl);
    CHECK(reloaded.sleepMinutes == settings.sleepMinutes);
    CHECK(reloaded.deepSleepMinutes == settings.deepSleepMinutes);
    CHECK(reloaded.colorMode == settings.colorMode);
    CHECK(reloaded.dpiStages == settings.dpiStages);
    CHECK(reloaded.activeStage == settings.activeStage);

    const r1::core::AppPreferences loadedPreferences = reloadedStore.loadPreferences();
    CHECK(loadedPreferences.devicePath == preferences.devicePath);
    CHECK(loadedPreferences.allDevices == preferences.allDevices);
    CHECK(loadedPreferences.minimizeToTray == preferences.minimizeToTray);
    CHECK(reloadedStore.lastKnownBatteryPercent() == 87);

    const r1::core::BuiltInProfile *efficiency =
        r1::core::findBuiltInProfile(QStringLiteral("Efficiency"));
    CHECK(efficiency != nullptr);
    if (efficiency) {
        const r1::core::DeviceSettings profileSettings =
            r1::core::applyProfile(reloaded, *efficiency);
        reloadedStore.saveDeviceSettings(profileSettings);
        const r1::core::DeviceSettings persisted =
            r1::core::SettingsStore().loadDeviceSettings();
        CHECK(persisted.pollingRate == efficiency->pollingRate);
        CHECK(persisted.keyResponseMs == efficiency->keyResponseMs);
        CHECK(persisted.angleSnap == efficiency->angleSnap);
        CHECK(persisted.rippleControl == efficiency->rippleControl);
        CHECK(persisted.sleepMinutes == efficiency->sleepMinutes);
        CHECK(persisted.deepSleepMinutes == efficiency->deepSleepMinutes);
        CHECK(persisted.dpiStages == settings.dpiStages);
        CHECK(persisted.activeStage == settings.activeStage);
    }
}

void testOffGridMigration()
{
    // A configuration written by an older build can hold values the sensor
    // cannot represent (for example a typed 12001). Loading it must snap them
    // onto the grid instead of handing an off-grid value to the encoder.
    {
        QSettings raw(QStringLiteral("AttackSharkR1Unofficial"), QStringLiteral("app"));
        raw.setValue(QStringLiteral("dpiValues"),
                     QStringList{QStringLiteral("12001"), QStringLiteral("51"),
                                 QStringLiteral("10049"), QStringLiteral("21999"),
                                 QStringLiteral("20150"), QStringLiteral("1234")});
        raw.remove(QStringLiteral("dpiActive"));
        raw.sync();
    }

    const r1::core::DeviceSettings loaded = r1::core::SettingsStore().loadDeviceSettings();
    CHECK(loaded.dpiStages[0] == 12000);
    CHECK(loaded.dpiStages[1] == 50);
    CHECK(loaded.dpiStages[2] == 10000);
    CHECK(loaded.dpiStages[3] == 21900);
    CHECK(loaded.dpiStages[4] == 20100);
    CHECK(loaded.dpiStages[5] == 1200);
    // The migrated settings are protocol-valid as loaded.
    CHECK(r1::core::isProtocolValid(loaded));
}

void testAutostart()
{
    const QString exec = QStringLiteral("/usr/bin/attackshark-r1-unofficial");
    CHECK(r1::system::setAutostartEnabled(true, exec));
    CHECK(r1::system::isAutostartEnabled());
    QFile file(r1::system::autostartEntryPath());
    CHECK(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(file.readAll());
    CHECK(content.contains(QStringLiteral("Name=Attack Shark R1 Unofficial")));
    CHECK(content.contains(QStringLiteral("Exec=") + exec));
    CHECK(r1::system::setAutostartEnabled(false));
    CHECK(!r1::system::isAutostartEnabled());
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QTemporaryDir configHome;
    if (!configHome.isValid()) {
        std::printf("FAIL: could not create temporary config directory\n");
        return 1;
    }
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

    testSanitization();
    testProtocolValidation();
    testProfiles();
    testPersistence();
    testOffGridMigration();
    testAutostart();

    if (failures == 0)
        std::printf("ALL SETTINGS TESTS PASSED\n");
    else
        std::printf("SETTINGS TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}