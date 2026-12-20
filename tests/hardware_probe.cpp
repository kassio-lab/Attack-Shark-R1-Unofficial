#include "core/device_settings.h"
#include "core/settings_store.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"

#include <QCoreApplication>

#include <cstdio>
#include <cstring>

namespace {

constexpr int kNoHardwareExitCode = 77;

void printDevices(const QList<r1::hardware::InputDeviceInfo> &devices)
{
    std::printf("Discovered %d input device(s):\n", static_cast<int>(devices.size()));
    for (const auto &device : devices) {
        std::printf("  %s | %s | VID:%04x PID:%04x\n",
                    device.devnode.toUtf8().constData(),
                    device.name.toUtf8().constData(),
                    device.vendorId, device.productId);
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);

    bool writeSettings = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--apply") == 0)
            writeSettings = true;
    }

    const QList<r1::hardware::InputDeviceInfo> devices =
        r1::hardware::enumerateInputDevices(false);
    printDevices(devices);
    if (devices.isEmpty()) {
        std::printf("SKIP: no Attack Shark mouse found; this test requires physical hardware.\n");
        return kNoHardwareExitCode;
    }

    const QString preferred = r1::hardware::findPreferredAttackSharkDevice();
    if (preferred.isEmpty()) {
        std::printf("FAIL: input device was listed but no preferred path was resolved.\n");
        return 1;
    }
    std::printf("Preferred input node: %s\n", preferred.toUtf8().constData());

    const auto battery = r1::hardware::readBattery(preferred);
    std::printf("Battery read: available=%s charging=%s percent=%d\n",
                battery.available ? "yes" : "no",
                battery.charging ? "yes" : "no",
                battery.percent);

    if (!writeSettings) {
        std::printf("Read-only hardware probe completed. Use --apply to test writing saved settings.\n");
        return 0;
    }

    const r1::core::DeviceSettings settings = r1::core::SettingsStore().loadDeviceSettings();
    const r1::hardware::ApplyResult result = r1::hardware::applySettings(preferred, settings);
    std::printf("Write test result: %s (rc=%d)\n",
                r1::hardware::describeApplyResult(result).toUtf8().constData(),
                static_cast<int>(result));
    if (result == r1::hardware::ApplyResult::Ok) {
        std::printf("The receiver acknowledged every report and the Report 0xA0 "
                    "read-back matched the saved settings.\n");
    }
    return result == r1::hardware::ApplyResult::Ok ? 0 : 1;
}