#include "hardware/mouse_controller.h"

#include "core/device_settings.h"
#include "hardware/device_discovery.h"
#include "hardware/protocol.h"
#include "hardware/usb_transport.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <QFileInfo>
#include <QDateTime>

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
            return false;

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

enum class WriteStatus {
    Ok,
    Rejected,
    Timeout,
    TransportError,
};

enum class VerifyStatus {
    Ok,
    ReadbackFailed,
    Mismatch,
};

long long monotonicMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void sleepMilliseconds(int milliseconds)
{
    if (milliseconds > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
    }
}

void drainStaleInterruptFrames(UsbSession &session)
{
    for (int i = 0; i < protocol::kStaleFrameDrainLimit; ++i) {
        uint8_t buffer[protocol::kBatteryPacketSize] = {};
        int bytesRead = 0;
        const InterruptStatus status = session.readInterrupt(
            protocol::kInterruptEndpoint, buffer, protocol::kBatteryPacketSize, 1,
            bytesRead);
        if (status != InterruptStatus::Data || bytesRead <= 0)
            break;
    }
}

WriteStatus sendWirelessReport(UsbSession &session, uint16_t reportId,
                               const std::vector<uint8_t> &report)
{
    const uint8_t expectedReportId = static_cast<uint8_t>(reportId & 0xff);
    bool everSent = false;

    for (int attempt = 0; attempt < protocol::kWirelessAckAttempts; ++attempt) {
        // Clear stale battery/event frames (and any unread ACK left by an
        // earlier, interrupted process) before the device sees a new command.
        drainStaleInterruptFrames(session);

        const bool sent = session.sendFeatureReport(reportId, report.data(), report.size());
        if (sent) {
            everSent = true;
            const long long deadline =
                monotonicMs() + protocol::kWirelessAckTimeoutMs;
            for (;;) {
                const int remaining = static_cast<int>(deadline - monotonicMs());
                if (remaining <= 0)
                    break;

                uint8_t buffer[protocol::kBatteryPacketSize] = {};
                int bytesRead = 0;
                const int slice = std::min(remaining, 100);
                const InterruptStatus status = session.readInterrupt(
                    protocol::kInterruptEndpoint, buffer,
                    protocol::kBatteryPacketSize, slice, bytesRead);
                if (status == InterruptStatus::Error)
                    break;
                if (status != InterruptStatus::Data || bytesRead <= 0)
                    continue;

                const std::optional<protocol::WriteAck> ack =
                    protocol::decodeWriteAckFrame(buffer, bytesRead);
                if (!ack || ack->reportId != expectedReportId)
                    continue;
                return ack->success ? WriteStatus::Ok : WriteStatus::Rejected;
            }
        }

        if (attempt + 1 < protocol::kWirelessAckAttempts)
            sleepMilliseconds(protocol::kWirelessRetryDelayMs);
    }

    return everSent ? WriteStatus::Timeout : WriteStatus::TransportError;
}

WriteStatus sendWiredReport(UsbSession &session, uint16_t reportId,
                            const std::vector<uint8_t> &report)
{
    for (int attempt = 0; attempt < protocol::kWiredWriteAttempts; ++attempt) {
        if (session.sendFeatureReport(reportId, report.data(), report.size())) {
            sleepMilliseconds(protocol::kWiredWriteDelayMs);
            return WriteStatus::Ok;
        }
        if (attempt + 1 < protocol::kWiredWriteAttempts)
            sleepMilliseconds(protocol::kWiredWriteDelayMs);
    }
    return WriteStatus::TransportError;
}

#ifdef R1_ENABLE_FAULT_INJECTION
// Test-only seam. A build with R1_ENABLE_FAULT_INJECTION defined (never the
// shipped binaries) can force a write session to fail just before the Nth
// setting report, which is how the rollback path is exercised against real
// firmware without waiting for the mouse to fall asleep at the wrong moment.
namespace fault_injection {

int &acceptedReports()
{
    static int count = 0;
    return count;
}

// Armed during the forward writes, disarmed while the snapshot is restored so
// the recovery itself is never injected.
bool &armed()
{
    static bool value = true;
    return value;
}

int limit()
{
    static const int value = [] {
        bool ok = false;
        const int parsed = qgetenv("R1_FAULT_INJECT_AFTER_REPORTS").toInt(&ok);
        return ok && parsed >= 0 ? parsed : -1;
    }();
    return value;
}

bool shouldFailBeforeNextReport()
{
    return armed() && limit() >= 0 && acceptedReports() >= limit();
}

} // namespace fault_injection
#endif

WriteStatus sendSynchronizedReport(UsbSession &session, bool wired,
                                   uint16_t reportId,
                                   const std::vector<uint8_t> &report)
{
    return wired ? sendWiredReport(session, reportId, report)
                 : sendWirelessReport(session, reportId, report);
}

// Read a firmware feature report through the Report 0xA0 permission handshake.
// The wireless receiver only grants one GET_FEATURE read per accepted 0xA0
// command, so each attempt re-sends the preamble and checks the grant once.
bool queryFeatureReport(UsbSession &session, bool wired, uint8_t targetReportId,
                        int targetLength, uint8_t argument,
                        std::vector<uint8_t> &result)
{
    static constexpr std::array<int, 5> kWiredSettleMs{{50, 100, 100, 100, 100}};
    static constexpr std::array<int, 5> kWirelessSettleMs{{60, 200, 500, 500, 500}};
    const auto &settle = wired ? kWiredSettleMs : kWirelessSettleMs;
    const int retryBackoffMs = wired ? 40 : 50;

    // FA61 echoes prep[2] in the header even for a shorter GET. Always ask
    // for its HID length, including during verification and rollback. Keep
    // the existing fallback sequence for the untested legacy FA55.
    const int wireLength = targetReportId == 0x05
                               ? 0x0F
                               : (targetReportId == 0x04 ? 0x38 : targetLength);

    for (int attempt = 0; attempt < 5; ++attempt) {
        if (attempt > 0)
            sleepMilliseconds(retryBackoffMs);

        const uint8_t prepLength = static_cast<uint8_t>(
            session.productId() == protocol::kPidWired || attempt == 4
                ? targetLength : wireLength);
        const std::array<uint8_t, 8> prep = protocol::buildQueryPrepReport(
            targetReportId, prepLength, argument);
        if (!session.sendFeatureReport(protocol::kReportIdQueryPrep, prep.data(),
                                       prep.size())) {
            continue;
        }

        sleepMilliseconds(settle[static_cast<size_t>(attempt)]);

        uint8_t ready[8] = {};
        if (!session.getFeatureReport(protocol::kReportIdQueryPrep, ready,
                                      sizeof ready, protocol::kReportTimeoutMs)) {
            continue;
        }
        if (!protocol::parseQueryReady(ready, static_cast<int>(sizeof ready)))
            continue;

        sleepMilliseconds(5);
        result.assign(static_cast<size_t>(targetLength), 0);
        const uint16_t getReportId =
            static_cast<uint16_t>(0x0300u | targetReportId);
        if (!session.getFeatureReport(getReportId, result.data(), result.size(),
                                      protocol::kReportTimeoutMs)) {
            continue;
        }
        if (result[0] == targetReportId)
            return true;
    }
    return false;
}

VerifyStatus verifyAppliedSettings(UsbSession &session, bool wired,
                                   const core::DeviceSettings &settings,
                                   const std::vector<uint8_t> &expectedConfig,
                                   const std::vector<uint8_t> &expectedDpi)
{
    std::vector<uint8_t> buffer;

    if (!queryFeatureReport(session, wired, 0x06, 9, 1, buffer))
        return VerifyStatus::ReadbackFailed;
    const std::optional<int> polling =
        protocol::decodePollingReport(buffer.data(), static_cast<int>(buffer.size()));
    if (!polling || *polling != settings.pollingRate)
        return VerifyStatus::Mismatch;

    if (!queryFeatureReport(session, wired, 0x05, wired ? 13 : 15, 1, buffer))
        return VerifyStatus::ReadbackFailed;
    const std::optional<protocol::ConfigReportState> config =
        protocol::decodeConfigReport(buffer.data(), static_cast<int>(buffer.size()));
    if (!config || buffer != expectedConfig)
        return VerifyStatus::Mismatch;
    if (config->colorModeNibble != protocol::effectiveColorModeNibble(settings)
        || config->sleepHalfMinutes != protocol::effectiveSleepHalfMinutes(settings)
        || config->deepSleepMinutes != settings.deepSleepMinutes
        || config->keyResponseMs != settings.keyResponseMs) {
        return VerifyStatus::Mismatch;
    }

    if (!queryFeatureReport(session, wired, 0x04, wired ? 52 : 56, 1, buffer))
        return VerifyStatus::ReadbackFailed;
    const std::optional<protocol::DpiReportState> dpi =
        protocol::decodeDpiReport(buffer.data(), static_cast<int>(buffer.size()));
    if (!dpi || buffer != expectedDpi)
        return VerifyStatus::Mismatch;
    if (dpi->angleSnap != settings.angleSnap
        || dpi->rippleControl != settings.rippleControl
        || dpi->enabledMask != 0x3F
        || dpi->activeStage != settings.activeStage) {
        return VerifyStatus::Mismatch;
    }
    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i) {
        const int value = settings.dpiStages[static_cast<size_t>(i)];
        const uint8_t expectedRegister = protocol::encodeDpi(value);
        const bool expectedMid = value >= 10100 && value <= 12000;
        const bool expectedOver12k = value > 12000;
        if (expectedRegister == 0
            || dpi->stageRegisters[static_cast<size_t>(i)] != expectedRegister
            || dpi->stageMid[static_cast<size_t>(i)] != expectedMid
            || dpi->stageOver12k[static_cast<size_t>(i)] != expectedOver12k) {
            return VerifyStatus::Mismatch;
        }
    }
    return VerifyStatus::Ok;
}

// Exact bytes of the three setting reports as stored in firmware. A rollback
// resends them verbatim: reconstructing the settings from the read-back and
// re-encoding would be lossy (several DPI steps share one register value, and
// lighting modes with no UI entry such as Static would be flattened to Off).
struct SettingsSnapshot {
    std::vector<uint8_t> dpi;
    std::vector<uint8_t> config;
    std::vector<uint8_t> polling;
};

bool readSnapshot(UsbSession &session, bool wired, SettingsSnapshot &out)
{
    if (!queryFeatureReport(session, wired, 0x06, 9, 1, out.polling))
        return false;
    if (!queryFeatureReport(session, wired, 0x05, wired ? 13 : 15, 1, out.config))
        return false;
    if (!queryFeatureReport(session, wired, 0x04, wired ? 52 : 56, 1, out.dpi))
        return false;
    return true;
}

bool sameSnapshot(const SettingsSnapshot &a, const SettingsSnapshot &b)
{
    return a.polling == b.polling && a.config == b.config && a.dpi == b.dpi;
}

// Keep the captured header, unused slots, colour table and trailing bytes.
// Only the sensor controls, stage registers, range flags and checksum change.
std::vector<uint8_t> patchDpi(const std::vector<uint8_t> &raw,
                              const core::DeviceSettings &settings, bool wired)
{
    auto result = raw;
    const auto encoded = protocol::buildDpiReport(settings, wired);
    if (raw.size() != encoded.size() || raw[1] != encoded[1] || raw[2] != 1
        || raw[3] > 1 || raw[4] > 1 || raw[5] != 0x3f || raw[6] > 0x3f)
        return {};
    std::copy(encoded.begin() + 3, encoded.begin() + 14, result.begin() + 3);
    std::copy(encoded.begin() + 16, encoded.begin() + 22, result.begin() + 16);
    result[24] = encoded[24];
    unsigned sum = 0;
    for (int i = 3; i <= 49; ++i)
        sum += result[i];
    result[50] = static_cast<uint8_t>(sum >> 8);
    result[51] = static_cast<uint8_t>(sum);
    return result;
}

} // namespace

ApplyResult applySettings(const QString &devnode, const core::DeviceSettings &settings,
                          int crossProcessWaitMs, const core::DeviceSettings *expectedState)
{
    if (!core::isProtocolValid(settings))
        return ApplyResult::InvalidSettings;

    pendingWriters().fetch_add(1);
    std::lock_guard<std::mutex> guard(deviceMutex());
    pendingWriters().fetch_sub(1);

    const std::optional<UsbLocation> location = resolveUsbLocation(devnode);
    if (!location)
        return ApplyResult::DeviceResolutionFailed;
    // Refuse anything that is not an Attack Shark unit before taking the
    // cross-process lock or opening the USB interface: "Show All" can select
    // another vendor's mouse and opening interface 2 would detach its driver.
    if (!isAuthorizedDevice(*location))
        return ApplyResult::UnsupportedDevice;

    // Another process (the GUI, or the helper while the GUI is open) may hold
    // the interface for a moment, for example during a background battery read.
    // Wait for it, then report a clear error instead of a generic transfer
    // failure. The wait is bounded by the caller so a busy interface cannot
    // block indefinitely.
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

    // Snapshot the current firmware state first. The three setting reports are
    // separate writes, so a session interrupted after some of them (the mouse
    // falling asleep mid-update is common) would otherwise leave the device
    // half-configured while the caller reports that nothing was applied. The
    // raw Report 0x05 is also the base for the new configuration report: bytes
    // whose semantics are not documented are preserved instead of being
    // overwritten with guessed values.
    SettingsSnapshot previous;
    if (!readSnapshot(session, wired, previous)
        || !decodeDeviceSnapshot(previous.polling, previous.config, previous.dpi)
        || previous.config[2] != 1)
        return ApplyResult::ReadbackFailed;

    const std::vector<uint8_t> sync = protocol::buildSyncPreambleReport(wired);
    const auto dpi = patchDpi(previous.dpi, settings, wired);
    const std::vector<uint8_t> config =
        protocol::buildConfigReportFromRaw(previous.config, settings, wired);
    if (config.empty() || dpi.empty())
        return ApplyResult::SnapshotFormatInvalid;
    if (expectedState
        && (previous.polling != protocol::buildPollingReport(expectedState->pollingRate)
            || previous.config != protocol::buildConfigReportFromRaw(previous.config, *expectedState, wired)
            || previous.dpi != patchDpi(previous.dpi, *expectedState, wired)))
        return ApplyResult::DeviceStateChanged;
    const std::vector<uint8_t> polling = protocol::buildPollingReport(settings.pollingRate);

    // The profile-sync preamble is sent first, followed by the three setting
    // reports. On wireless every report must be acknowledged with status 0;
    // closing the interface before the final ACK loses that report.
    const std::array<std::pair<uint16_t, const std::vector<uint8_t> *>, 4> reports{{
        {protocol::kReportIdSync, &sync},
        {protocol::kReportIdDpi, &dpi},
        {protocol::kReportIdConfig, &config},
        {protocol::kReportIdPolling, &polling},
    }};
    // A setting report was sent to the device. Even a missing ACK does not
    // mean it was ignored: the firmware may have applied it before going to
    // sleep, which is how a session can end half-configured.
    bool settingsSent = false;

    // Undo a partially applied update by resending the exact bytes read before
    // the session started. If the read-back shows the device is still in the
    // snapshotted state, nothing was changed and the original failure stands.
    const auto rollback = [&](ApplyResult failure) {
        if (!settingsSent)
            return failure;

        SettingsSnapshot current;
        if (readSnapshot(session, wired, current) && sameSnapshot(current, previous))
            return failure;

#ifdef R1_ENABLE_FAULT_INJECTION
        fault_injection::armed() = false;
#endif
        const std::array<std::pair<uint16_t, const std::vector<uint8_t> *>, 3> restore{{
            {protocol::kReportIdDpi, &previous.dpi},
            {protocol::kReportIdConfig, &previous.config},
            {protocol::kReportIdPolling, &previous.polling},
        }};
        for (const auto &entry : restore) {
            if (sendSynchronizedReport(session, wired, entry.first, *entry.second)
                != WriteStatus::Ok) {
                return ApplyResult::RollbackFailed;
            }
        }

        SettingsSnapshot restored;
        if (!readSnapshot(session, wired, restored) || !sameSnapshot(restored, previous))
            return ApplyResult::RollbackFailed;
        return ApplyResult::RolledBack;
    };

    for (const auto &entry : reports) {
#ifdef R1_ENABLE_FAULT_INJECTION
        if (entry.first != protocol::kReportIdSync
            && fault_injection::shouldFailBeforeNextReport()) {
            return rollback(ApplyResult::AcknowledgmentTimeout);
        }
#endif
        const WriteStatus status =
            sendSynchronizedReport(session, wired, entry.first, *entry.second);
        if (status != WriteStatus::TransportError
            && entry.first != protocol::kReportIdSync) {
            settingsSent = true;
#ifdef R1_ENABLE_FAULT_INJECTION
            if (status == WriteStatus::Ok)
                ++fault_injection::acceptedReports();
#endif
        }
        if (status == WriteStatus::Rejected)
            return rollback(ApplyResult::DeviceRejected);
        if (status == WriteStatus::Timeout)
            return rollback(ApplyResult::AcknowledgmentTimeout);
        if (status != WriteStatus::Ok)
            return rollback(ApplyResult::TransferFailed);
    }

    // Both verification failures come after every report was written, so the
    // device is in the new state and must be restored before reporting them.
    const VerifyStatus verify = verifyAppliedSettings(session, wired, settings, config, dpi);
    if (verify == VerifyStatus::ReadbackFailed)
        return rollback(ApplyResult::VerificationReadFailed);
    if (verify == VerifyStatus::Mismatch)
        return rollback(ApplyResult::VerificationFailed);

    return ApplyResult::Ok;
}

protocol::BatteryReading readBattery(const QString &devnode)
{
    using protocol::BatteryStatus;
    protocol::BatteryReading reading;

    const std::optional<UsbLocation> location = resolveUsbLocation(devnode);
    if (!location)
        return reading;

    // Battery polling runs every 60 s against whatever node is selected. Never
    // open a foreign device just to read a battery report it does not have.
    if (!isAuthorizedDevice(*location))
        return reading;

    if (protocol::isWiredProduct(location->productId)) {
        reading.status = BatteryStatus::Wired;
        return reading;
    }

    // A write requested while this read is in progress takes priority: the
    // user is waiting for a click to finish, whereas a battery refresh can be
    // retried on the next timer tick. Check before blocking on the mutex and
    // again between interrupt reads.
    reading.status = BatteryStatus::Busy;
    if (pendingWriters().load() > 0)
        return reading;

    std::unique_lock<std::mutex> guard(deviceMutex(), std::try_to_lock);
    if (!guard.owns_lock())
        return reading;

    // Do not queue behind a write happening in another process: a battery
    // refresh is best-effort and can be retried on the next timer tick.
    DeviceLock crossProcessLock;
    if (!crossProcessLock.acquire(*location, 0))
        return reading;

    UsbSession session;
    reading.status = BatteryStatus::Error;
    if (session.open(*location, protocol::kControlInterface) != OpenStatus::Ok)
        return reading;

    reading.status = BatteryStatus::Timeout;
    int validFrames = 0;
    for (int attempt = 0;
         attempt < protocol::kBatteryMaxAttempts
         && validFrames < protocol::kBatteryRequiredFrames;
         ++attempt) {
        if (pendingWriters().load() > 0) {
            if (!reading.available)
                reading.status = BatteryStatus::Busy;
            break;
        }
        uint8_t buffer[protocol::kBatteryPacketSize] = {};
        int bytesRead = 0;
        const InterruptStatus status = session.readInterrupt(
            protocol::kBatteryEndpoint, buffer, protocol::kBatteryPacketSize,
            protocol::kBatteryTransferTimeoutMs, bytesRead);
        if (status == InterruptStatus::Error) {
            reading = {};
            reading.status = BatteryStatus::Error;
            return reading;
        }
        if (bytesRead < protocol::kBatteryMinPacketLength)
            continue;

        const std::optional<protocol::BatteryReading> frame =
            protocol::decodeBatteryFrame(buffer, bytesRead);
        if (frame) {
            // A level-only 0x60 does not supersede the charging status of
            // a matching 0x40 from this same short acquisition.
            if (!(reading.chargeKnown && frame->frame[2] == 0x60
                  && reading.percent == frame->percent)) {
                reading = *frame;
                reading.receivedMs = QDateTime::currentMSecsSinceEpoch();
            }
            ++validFrames;
        } else if (!reading.available && buffer[0] == 3 && buffer[1] == 0x10
                   && (buffer[2] == 0x40 || buffer[2] == 0x60)) {
            reading.status = BatteryStatus::InvalidFrame;
        }
    }
    return reading;
}

std::optional<DeviceSnapshot> decodeDeviceSnapshot(
    const std::vector<uint8_t> &pollingReport,
    const std::vector<uint8_t> &configReport,
    const std::vector<uint8_t> &dpiReport)
{
    const std::optional<int> polling = protocol::decodePollingReport(
        pollingReport.data(), static_cast<int>(pollingReport.size()));
    if (!polling)
        return std::nullopt;

    const std::optional<protocol::ConfigReportState> config =
        protocol::decodeConfigReport(configReport.data(),
                                     static_cast<int>(configReport.size()));
    if (!config)
        return std::nullopt;

    const std::optional<protocol::DpiReportState> dpi =
        protocol::decodeDpiReport(dpiReport.data(),
                                  static_cast<int>(dpiReport.size()));
    if (!dpi)
        return std::nullopt;

    DeviceSnapshot snapshot;
    core::DeviceSettings &settings = snapshot.settings;

    settings.pollingRate = *polling;
    settings.angleSnap = dpi->angleSnap;
    settings.rippleControl = dpi->rippleControl;
    // decodeDpiReport() only accepts 1..6, so no silent fallback is needed.
    settings.activeStage = dpi->activeStage;

    snapshot.storedColorModeNibble = config->colorModeNibble;
    if (config->colorMode < 0) {
        snapshot.colorModeRepresentable = false;
        settings.colorMode = 0;
        settings.preservedColorModeNibble = config->colorModeNibble;
    } else {
        snapshot.colorModeRepresentable = true;
        settings.colorMode = config->colorMode;
        settings.preservedColorModeNibble = -1;
    }

    if (config->sleepHalfMinutes % 2 != 0) {
        settings.sleepMinutes = std::clamp(config->sleepHalfMinutes / 2,
                                           core::kMinSleepMinutes,
                                           core::kMaxSleepMinutes);
        settings.preservedSleepHalfMinutes = config->sleepHalfMinutes;
    } else {
        settings.sleepMinutes = std::clamp(config->sleepHalfMinutes / 2,
                                           core::kMinSleepMinutes,
                                           core::kMaxSleepMinutes);
        settings.preservedSleepHalfMinutes = -1;
    }
    settings.deepSleepMinutes = config->deepSleepMinutes;
    settings.keyResponseMs = config->keyResponseMs;

    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i) {
        const int decoded = protocol::decodeDpi(
            dpi->stageRegisters[static_cast<size_t>(i)],
            dpi->stageMid[static_cast<size_t>(i)],
            dpi->stageOver12k[static_cast<size_t>(i)]);
        if (decoded <= 0)
            return std::nullopt; // Unrecognized stage register: do not guess.
        settings.dpiStages[static_cast<size_t>(i)] = decoded;
    }

    return snapshot;
}

ReadResult readSettings(const QString &devnode)
{
    ReadResult result;

    const std::optional<UsbLocation> location = resolveUsbLocation(devnode);
    if (!location) {
        result.status = ReadStatus::DeviceResolutionFailed;
        return result;
    }
    if (!isAuthorizedDevice(*location)) {
        result.status = ReadStatus::UnsupportedDevice;
        return result;
    }

    // A read is best-effort and must never queue behind another process: the
    // UI retries on demand, just like the battery refresh.
    if (pendingWriters().load() > 0) {
        result.status = ReadStatus::Busy;
        return result;
    }

    std::lock_guard<std::mutex> guard(deviceMutex());
    DeviceLock crossProcessLock;
    if (!crossProcessLock.acquire(*location, 0)) {
        result.status = ReadStatus::Busy;
        return result;
    }

    UsbSession session;
    if (session.open(*location, protocol::kControlInterface) != OpenStatus::Ok) {
        result.status = ReadStatus::DeviceUnavailable;
        return result;
    }

    const bool wired = protocol::isWiredProduct(location->productId);
    std::vector<uint8_t> pollingReport;
    std::vector<uint8_t> configReport;
    std::vector<uint8_t> dpiReport;

    if (!queryFeatureReport(session, wired, 0x06, 9, 1, pollingReport)) {
        result.status = ReadStatus::TransferFailed;
        return result;
    }
    if (!queryFeatureReport(session, wired, 0x05, wired ? 13 : 15, 1,
                            configReport)) {
        result.status = ReadStatus::TransferFailed;
        return result;
    }
    if (!queryFeatureReport(session, wired, 0x04, wired ? 52 : 56, 1,
                            dpiReport)) {
        result.status = ReadStatus::TransferFailed;
        return result;
    }

    std::optional<DeviceSnapshot> snapshot =
        decodeDeviceSnapshot(pollingReport, configReport, dpiReport);
    if (!snapshot) {
        result.status = ReadStatus::InvalidResponse;
        return result;
    }

    result.status = ReadStatus::Ok;
    result.snapshot = std::move(snapshot);
    return result;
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
    case ApplyResult::DeviceRejected:
        return QStringLiteral("Mouse rejected the settings (firmware status non-zero)");
    case ApplyResult::AcknowledgmentTimeout:
        return QStringLiteral("Mouse did not acknowledge the settings — wake the mouse and try again");
    case ApplyResult::ReadbackFailed:
        return QStringLiteral("Pre-write snapshot: USB query or validation of 0x06/05/04 failed. No settings sent");
    case ApplyResult::SnapshotFormatInvalid:
        return QStringLiteral("Pre-write snapshot: incompatible 0x04 or 0x05 header or fields. No settings sent");
    case ApplyResult::VerificationReadFailed:
        return QStringLiteral("Post-write verification: could not read the settings back");
    case ApplyResult::VerificationFailed:
        return QStringLiteral("Settings were not confirmed by the mouse (read-back mismatch)");
    case ApplyResult::RolledBack:
        return QStringLiteral("The update failed part-way and the previous settings "
                              "were restored; the mouse is unchanged");
    case ApplyResult::RollbackFailed:
        return QStringLiteral("The update stopped part-way and the previous settings "
                              "could not be restored. Stop writing, wake the mouse and "
                              "use Read from mouse to inspect its state");
    case ApplyResult::DeviceStateChanged:
        return QStringLiteral("Mouse settings changed since the last read. Nothing was sent. "
                              "Use Read from mouse before editing again");
    case ApplyResult::UnsupportedDevice:
        return QStringLiteral("Not an Attack Shark mouse (expected USB IDs "
                              "1d57:fa60, 1d57:fa61 or 1d57:fa55); nothing was sent");
    }
    return QStringLiteral("Unknown error");
}

} // namespace r1::hardware
