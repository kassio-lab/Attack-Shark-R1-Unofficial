#include "hardware/mouse_controller.h"

#include "core/device_settings.h"
#include "hardware/device_discovery.h"
#include "hardware/protocol.h"
#include "hardware/usb_transport.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace r1::hardware {

namespace {

void waitBetweenReports()
{
    std::this_thread::sleep_for(std::chrono::milliseconds(protocol::kCommandSpacingMs));
}

} // namespace

ApplyResult applySettings(const QString &devnode, const core::DeviceSettings &settings)
{
    if (!core::isProtocolValid(settings))
        return ApplyResult::InvalidSettings;

    const std::optional<UsbLocation> location = resolveUsbLocation(devnode);
    if (!location)
        return ApplyResult::DeviceResolutionFailed;

    const bool wired = protocol::isWiredProduct(location->productId);

    UsbSession session;
    const OpenStatus openStatus = session.open(*location, protocol::kControlInterface);
    if (openStatus == OpenStatus::BackendUnavailable)
        return ApplyResult::BackendInitializationFailed;
    if (openStatus != OpenStatus::Ok)
        return ApplyResult::TransferFailed;

    const std::vector<uint8_t> polling = protocol::buildPollingReport(settings.pollingRate);
    const bool pollingOk = session.sendFeatureReport(protocol::kReportIdPolling,
                                                     polling.data(), polling.size());
    waitBetweenReports();

    const std::vector<uint8_t> config = protocol::buildConfigReport(
        settings.colorMode, settings.sleepMinutes,
        settings.deepSleepMinutes, settings.keyResponseMs, wired);
    const bool configOk = session.sendFeatureReport(protocol::kReportIdConfig,
                                                    config.data(), config.size());
    waitBetweenReports();

    const std::vector<uint8_t> dpi = protocol::buildDpiReport(settings, wired);
    const bool dpiOk = session.sendFeatureReport(protocol::kReportIdDpi,
                                                 dpi.data(), dpi.size());

    return (pollingOk && configOk && dpiOk) ? ApplyResult::Ok : ApplyResult::TransferFailed;
}

protocol::BatteryReading readBattery(const QString &devnode)
{
    protocol::BatteryReading reading;

    const std::optional<UsbLocation> location = resolveUsbLocation(devnode);
    if (!location)
        return reading;

    if (protocol::isWiredProduct(location->productId)) {
        reading.available = true;
        reading.charging = true;
        reading.percent = -1;
        return reading;
    }

    UsbSession session;
    if (session.open(*location, protocol::kControlInterface) != OpenStatus::Ok)
        return reading;

    int validFrames = 0;
    for (int attempt = 0;
         attempt < protocol::kBatteryMaxAttempts
         && validFrames < protocol::kBatteryRequiredFrames;
         ++attempt) {
        uint8_t buffer[protocol::kBatteryPacketSize] = {};
        int bytesRead = 0;
        const InterruptStatus status = session.readInterrupt(
            protocol::kBatteryEndpoint, buffer, protocol::kBatteryPacketSize,
            protocol::kBatteryTransferTimeoutMs, bytesRead);
        if (status == InterruptStatus::Error)
            break;
        if (bytesRead < protocol::kBatteryMinPacketLength)
            continue;

        const std::optional<protocol::BatteryReading> frame =
            protocol::decodeBatteryFrame(buffer, bytesRead);
        if (frame) {
            reading = *frame;
            ++validFrames;
        }
    }
    return reading;
}

QString describeApplyResult(ApplyResult result)
{
    switch (result) {
    case ApplyResult::Ok:
        return QStringLiteral("OK");
    case ApplyResult::InvalidSettings:
        return QStringLiteral("Invalid settings");
    case ApplyResult::BackendInitializationFailed:
        return QStringLiteral("USB backend initialization failed");
    case ApplyResult::DeviceResolutionFailed:
        return QStringLiteral("Device resolution failed");
    case ApplyResult::TransferFailed:
        return QStringLiteral("USB transfer failed");
    }
    return QStringLiteral("Unknown error");
}

} // namespace r1::hardware
