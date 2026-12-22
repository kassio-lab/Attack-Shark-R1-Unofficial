#include "cli/cli_support.h"
#include "core/device_settings.h"
#include "core/settings_store.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"

#include <QCoreApplication>
#include <QThread>

#include <cstdio>

namespace {

constexpr int kDiscoveryAttempts = 20;
constexpr int kDiscoveryIntervalMs = 500;

void reportError(const QString &message)
{
    std::fprintf(stderr, "[attackshark-apply] %s\n", message.toUtf8().constData());
}

// The input node can take a moment to appear when the cable is plugged in, so
// poll the discovery backend briefly before giving up.
QString awaitDeviceNode(const QString &preferred)
{
    for (int attempt = 0; attempt < kDiscoveryAttempts; ++attempt) {
        const QList<r1::hardware::InputDeviceInfo> devices =
            r1::hardware::enumerateInputDevices(false);
        if (!preferred.isEmpty() && r1::cli::isAuthorizedDevicePath(preferred, devices))
            return preferred;
        if (preferred.isEmpty() && devices.size() == 1)
            return devices.first().devnode;
        if (preferred.isEmpty() && devices.size() > 1)
            return {};
        QThread::msleep(kDiscoveryIntervalMs);
    }
    return {};
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc == 2 && application.arguments().at(1) == QStringLiteral("--version")) {
        std::puts("attackshark-r1-unofficial-apply " R1_REVISION);
        return 0;
    }
    if (argc != 1) {
        reportError(QStringLiteral("Usage: attackshark-r1-unofficial-apply [--version]"));
        return 2;
    }

    const r1::core::DeviceSettings settings =
        r1::core::SettingsStore().loadDeviceSettings();

    const QString preferred = r1::core::SettingsStore().loadPreferences().devicePath;
    const QString devicePath = awaitDeviceNode(preferred);
    if (devicePath.isEmpty()) {
        reportError(r1::cli::missingDeviceMessage()
                    + QStringLiteral(" Select a single available device in Settings and press OK."));
        return 1;
    }

    // The helper is normally started by a desktop autostart entry, so it must
    // never write to a mouse this project does not own. enumerateInputDevices()
    // already filters by vendor and product; this is the explicit, final guard
    // so the reason is reported to the user instead of surfacing as a transfer
    // error from a foreign HID interface.
    const QList<r1::hardware::InputDeviceInfo> matches =
        r1::hardware::enumerateInputDevices(false);
    if (!r1::cli::isAuthorizedDevicePath(devicePath, matches)) {
        reportError(r1::cli::unauthorizedDeviceMessage(devicePath));
        return 1;
    }

    // No window to keep responsive here, so wait as long as the GUI's
    // background battery read can hold the interface.
    const r1::hardware::ApplyResult outcome = r1::hardware::applySettings(
        devicePath, settings, r1::hardware::kHeadlessApplyWaitMs);
    if (outcome != r1::hardware::ApplyResult::Ok) {
        reportError(QStringLiteral("Could not apply settings to %1: %2 (%3)")
                        .arg(devicePath,
                             r1::hardware::describeApplyResult(outcome),
                             QString::number(static_cast<int>(outcome))));
        return 1;
    }

    reportError(QStringLiteral("Settings applied successfully to %1").arg(devicePath));
    return 0;
}
