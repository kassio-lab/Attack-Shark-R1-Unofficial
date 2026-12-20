#include "hardware/mouse_controller.h"

#include "core/device_settings.h"
#include "hardware/device_discovery.h"
#include "hardware/protocol.h"
#include "hardware/usb_transport.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include <QFileInfo>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace r1::hardware {

namespace {

// Only one USB session may use the mouse at a time. The GUI reads the battery
// in a worker thread while the user can press Apply, and two concurrent
// sessions on the same interface make the second one fail with a transfer
// error. Both entry points therefore serialize on this mutex.
std::mutex &deviceMutex()
{
    static std::mutex mutex;
    return mutex;
}

// Set while a caller is waiting to write settings. A battery read in progress
// checks it between attempts so it can give up early instead of making the
// write wait for the whole retry window.
std::atomic<int> &pendingWriters()
{
    static std::atomic<int> count{0};
    return count;
}

void waitBetweenReports()
{
    std::this_thread::sleep_for(std::chrono::milliseconds(protocol::kCommandSpacingMs));
}

// The GUI and the headless helper are separate processes, so the in-process
// mutex above cannot keep them from claiming the same USB interface at once:
// the loser would fail with a bare "USB transfer failed". Serialize across
// processes with a lock file under the user runtime directory.
QString deviceLockPath(const UsbLocation &location)
{
    const QString key = QStringLiteral("%1-%2")
                            .arg(location.vendorId, 4, 16, QLatin1Char('0'))
                            .arg(location.productId, 4, 16, QLatin1Char('0'));

    QString directory = QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
    if (directory.isEmpty() || !QFileInfo(directory).isWritable())
        directory = QStringLiteral("/tmp");

    return QStringLiteral("%1/attackshark-r1-%2-%3.lock")
        .arg(directory, QString::number(::getuid()), key);
}

// Bounded, non-blocking-friendly lock around one USB session.
class DeviceLock
{
public:
    // blockingMs <= 0 means "do not wait": fail immediately when busy.
    bool acquire(const UsbLocation &location, int blockingMs)
    {
        const QString path = deviceLockPath(location);
        m_fd = ::open(path.toLocal8Bit().constData(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        if (m_fd < 0)
            return true; // Cannot create a lock file: do not block the user.

        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(blockingMs);
        for (;;) {
            if (::flock(m_fd, LOCK_EX | LOCK_NB) == 0)
                return true;
            if (blockingMs <= 0
                || std::chrono::steady_clock::now() >= deadline) {
                ::close(m_fd);
                m_fd = -1;
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    ~DeviceLock()
    {
        if (m_fd >= 0) {
            ::flock(m_fd, LOCK_UN);
            ::close(m_fd);
        }
    }

    DeviceLock() = default;
    DeviceLock(const DeviceLock &) = delete;
    DeviceLock &operator=(const DeviceLock &) = delete;

private:
    int m_fd = -1;
};

} // namespace

ApplyResult applySettings(const QString &devnode, const core::DeviceSettings &settings,
                          int crossProcessWaitMs)
{
    if (!core::isProtocolValid(settings))
        return ApplyResult::InvalidSettings;

    pendingWriters().fetch_add(1);
    std::lock_guard<std::mutex> guard(deviceMutex());
    pendingWriters().fetch_sub(1);

    const std::optional<UsbLocation> location = resolveUsbLocation(devnode);
    if (!location)
        return ApplyResult::DeviceResolutionFailed;

    // Another process (the GUI, or the helper while the GUI is open) may hold
    // the interface for a moment, for example during a background battery read.
    // Wait for it, then report a clear error instead of a generic transfer
    // failure. The wait is bounded by the caller because the GUI runs this on
    // its window thread.
    DeviceLock crossProcessLock;
    if (!crossProcessLock.acquire(*location, crossProcessWaitMs))
        return ApplyResult::DeviceBusy;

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

    // A write requested while this read is in progress takes priority: the
    // user is waiting for a click to finish, whereas a battery refresh can be
    // retried on the next timer tick. Check before blocking on the mutex and
    // again between interrupt reads.
    if (pendingWriters().load() > 0)
        return reading;

    std::lock_guard<std::mutex> guard(deviceMutex());

    // Do not queue behind a write happening in another process: a battery
    // refresh is best-effort and can be retried on the next timer tick.
    DeviceLock crossProcessLock;
    if (!crossProcessLock.acquire(*location, 0))
        return reading;

    UsbSession session;
    if (session.open(*location, protocol::kControlInterface) != OpenStatus::Ok)
        return reading;

    int validFrames = 0;
    for (int attempt = 0;
         attempt < protocol::kBatteryMaxAttempts
         && validFrames < protocol::kBatteryRequiredFrames;
         ++attempt) {
        if (pendingWriters().load() > 0)
            break;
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
    case ApplyResult::DeviceBusy:
        return QStringLiteral("Device busy — another Attack Shark tool is using it, try again");
    case ApplyResult::TransferFailed:
        return QStringLiteral("USB transfer failed");
    }
    return QStringLiteral("Unknown error");
}

} // namespace r1::hardware
