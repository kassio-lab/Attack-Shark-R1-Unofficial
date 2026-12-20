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
QString awaitDeviceNode()
{
    for (int attempt = 0; attempt < kDiscoveryAttempts; ++attempt) {
        const QList<r1::hardware::InputDeviceInfo> devices =
            r1::hardware::enumerateInputDevices(false);
        if (!devices.isEmpty())
            return devices.first().devnode;
        QThread::msleep(kDiscoveryIntervalMs);
    }
    return {};
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);

    const r1::core::DeviceSettings settings =
        r1::core::SettingsStore().loadDeviceSettings();

    const QString devicePath = awaitDeviceNode();
    if (devicePath.isEmpty()) {
        reportError(QStringLiteral(
            "No Attack Shark mouse found (expected USB IDs 1d57:fa60 or 1d57:fa61)."));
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
