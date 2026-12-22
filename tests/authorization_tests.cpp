#include "cli/cli_support.h"
#include "core/device_settings.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"
#include "hardware/protocol.h"
#include "hardware/test_isolation.h"
#include "hardware/usb_access_stats.h"
#include "hardware/usb_transport.h"

#include <QCoreApplication>

#include <atomic>
#include <algorithm>
#include <map>
#include <cstdio>
#include <memory>

namespace {

int failures = 0;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL: %s (line %d)\n", #condition, __LINE__); \
            ++failures; \
        } \
    } while (0)

using r1::hardware::InputDeviceInfo;
using r1::hardware::UsbLocation;

InputDeviceInfo makeDevice(uint16_t vendorId, uint16_t productId)
{
    InputDeviceInfo info;
    info.devnode = QStringLiteral("/dev/input/mouse-test");
    info.name = QStringLiteral("test");
    info.vendorId = vendorId;
    info.productId = productId;
    return info;
}

struct FakeTransportState {
    std::atomic<int> openCalls{0};
    std::atomic<int> closeCalls{0};
    std::atomic<int> sendCalls{0};
    std::atomic<int> getCalls{0};
    std::atomic<int> interruptCalls{0};
};

std::shared_ptr<FakeTransportState> installFakeTransport()
{
    auto state = std::make_shared<FakeTransportState>();
    auto transport = std::make_shared<r1::hardware::UsbTestTransport>();
    transport->open = [state](const UsbLocation &, uint8_t) {
        ++state->openCalls;
        return r1::hardware::OpenStatus::Ok;
    };
    transport->close = [state]() { ++state->closeCalls; };
    transport->sendFeatureReport =
        [state](uint16_t, const uint8_t *, std::size_t) {
            ++state->sendCalls;
            return true;
        };
    transport->getFeatureReport =
        [state](uint16_t, uint8_t *, std::size_t, int) {
            ++state->getCalls;
            return false;
        };
    transport->readInterrupt =
        [state](uint8_t, uint8_t *, int, int, int &bytesRead) {
            ++state->interruptCalls;
            bytesRead = 0;
            return r1::hardware::InterruptStatus::Error;
        };
    r1::hardware::setUsbTestTransportForTests(transport);
    return state;
}

// RAII guard so a test failure can never leave a simulated seam installed for
// later tests.
struct SeamGuard {
    SeamGuard()
    {
        r1::hardware::setUsbLocationResolverForTests({});
        r1::hardware::setUsbTestTransportForTests(nullptr);
    }
    ~SeamGuard()
    {
        r1::hardware::setUsbLocationResolverForTests({});
        r1::hardware::setUsbTestTransportForTests(nullptr);
    }
};

// The whole authorization table, including the devices that are common on a
// desktop and must never be written to: USB hubs, a Synaptics touchpad, an
// unrelated keyboard/mouse combo and an Attack Shark vendor ID with an unknown
// product ID. This is pure VID/PID authorization and needs no gate.
void testAuthorizationTable()
{
    using namespace r1::hardware;

    CHECK(isAttackSharkVendor(r1::hardware::protocol::kAttackSharkVendorId));
    CHECK(!isAttackSharkVendor(0x1d6b)); // Linux Foundation root hub
    CHECK(!isAttackSharkVendor(0x06cb)); // Synaptics
    CHECK(!isAttackSharkVendor(0x1c4f)); // SiGma Micro

    CHECK(isSupportedProduct(r1::hardware::protocol::kPidWireless));
    CHECK(isSupportedProduct(r1::hardware::protocol::kPidWired));
    CHECK(isSupportedProduct(r1::hardware::protocol::kPidWiredLegacy));
    CHECK(!isSupportedProduct(0x1234));
    CHECK(!isSupportedProduct(0x0002));

    const uint16_t attackShark = r1::hardware::protocol::kAttackSharkVendorId;
    const struct {
        uint16_t vendor;
        uint16_t product;
        bool authorized;
        const char *what;
    } cases[] = {
        {attackShark, r1::hardware::protocol::kPidWireless, true, "2.4 GHz receiver"},
        {attackShark, r1::hardware::protocol::kPidWired, true, "wired"},
        {attackShark, r1::hardware::protocol::kPidWiredLegacy, true, "wired legacy"},
        {attackShark, 0x1234, false, "wrong Attack Shark product"},
        {0x1d6b, 0x0002, false, "USB 2.0 root hub"},
        {0x1d6b, 0x0003, false, "USB 3.0 root hub"},
        {0x06cb, 0xce2d, false, "Synaptics touchpad"},
        {0x1c4f, 0x0084, false, "SiGma Micro keyboard/mouse"},
        {0x8087, 0x0aaa, false, "Intel Bluetooth"},
        {0x0000, 0x0000, false, "empty location"},
    };
    for (const auto &entry : cases) {
        const UsbLocation location{entry.vendor, entry.product, 1, 1};
        const InputDeviceInfo device = makeDevice(entry.vendor, entry.product);
        if (isAuthorizedDevice(location) != entry.authorized) {
            std::printf("FAIL: location %04x:%04x (%s) authorized=%d, expected %d\n",
                        entry.vendor, entry.product, entry.what,
                        isAuthorizedDevice(location), entry.authorized);
            ++failures;
        }
        if (isAuthorizedDevice(device) != entry.authorized) {
            std::printf("FAIL: device %04x:%04x (%s) authorized=%d, expected %d\n",
                        entry.vendor, entry.product, entry.what,
                        isAuthorizedDevice(device), entry.authorized);
            ++failures;
        }
    }
}

// Deterministic replacement for the old physical-device check: no foreign or
// authorized USB device is attached or opened. The resolver and transport are
// both simulated, and the global hardware gate is deliberately OFF so this test
// proves the VID/PID guard itself refuses unauthorized devices.
void testForeignDeviceIsRefusedWithoutGlobalGate()
{
    using namespace r1::hardware;
    CHECK(!hardwareDisabledForTests());

    SeamGuard guard;
    const auto fake = installFakeTransport();

    const QString foreignNode = QStringLiteral("/dev/input/mouse-foreign-sim");
    const QString unknownVendorProductNode =
        QStringLiteral("/dev/input/mouse-unknown-product-sim");
    const UsbLocation foreignLocation{0x1c4f, 0x0084, 3, 7};
    const UsbLocation unknownProductLocation{protocol::kAttackSharkVendorId, 0x1234, 3, 8};
    setUsbLocationResolverForTests(
        [&](const QString &path) -> std::optional<UsbLocation> {
            if (path == foreignNode)
                return foreignLocation;
            if (path == unknownVendorProductNode)
                return unknownProductLocation;
            return std::nullopt;
        });

    r1::core::DeviceSettings settings;
    usb_stats::resetCounters();

    // Apply: refused as UnsupportedDevice before USB is touched.
    const ApplyResult applyResult = applySettings(foreignNode, settings);
    CHECK(applyResult == ApplyResult::UnsupportedDevice);
    CHECK(!describeApplyResult(applyResult).isEmpty());
    CHECK(describeApplyResult(applyResult)
              .contains(QStringLiteral("1d57"), Qt::CaseInsensitive));

    // Battery refresh must not open it either.
    CHECK(!readBattery(foreignNode).available);

    // "Read from mouse" uses the same guard and returns no snapshot.
    const ReadResult readResult = readSettings(foreignNode);
    CHECK(!readResult.ok());
    CHECK(!readResult.snapshot.has_value());
    CHECK(readResult.status == ReadStatus::UnsupportedDevice);

    // Attack Shark vendor with an unknown product ID is also refused.
    CHECK(applySettings(unknownVendorProductNode, settings)
          == ApplyResult::UnsupportedDevice);
    CHECK(!readBattery(unknownVendorProductNode).available);
    CHECK(readSettings(unknownVendorProductNode).status
          == ReadStatus::UnsupportedDevice);

    // Defence in depth: even a caller that hands the location straight to the
    // transport is refused before the (simulated) transport can be opened.
    UsbSession session;
    CHECK(session.open(foreignLocation, protocol::kControlInterface)
          == OpenStatus::DeviceUnavailable);
    CHECK(!session.isOpen());
    CHECK(session.open(unknownProductLocation, protocol::kControlInterface)
          == OpenStatus::DeviceUnavailable);
    CHECK(!session.isOpen());

    CHECK(fake->openCalls.load() == 0);
    CHECK(fake->sendCalls.load() == 0);
    CHECK(fake->getCalls.load() == 0);
    CHECK(fake->interruptCalls.load() == 0);
    CHECK(usb_stats::counters().openAttempts == 0);
    CHECK(usb_stats::counters().interfacesClaimed == 0);
}

// The simulated seams are real: an authorized location does reach the
// transport, so the zeroes above are caused by authorization rather than by a
// dead test double.
void testAuthorizedDeviceUsesSimulatedTransport()
{
    using namespace r1::hardware;
    CHECK(!hardwareDisabledForTests());

    SeamGuard guard;
    const auto fake = installFakeTransport();

    const QString wiredNode = QStringLiteral("/dev/input/mouse-authorized-wired-sim");
    const UsbLocation wiredLocation{protocol::kAttackSharkVendorId,
                                    protocol::kPidWired, 4, 9};
    setUsbLocationResolverForTests(
        [&](const QString &path) -> std::optional<UsbLocation> {
            if (path == wiredNode)
                return wiredLocation;
            return std::nullopt;
        });

    const protocol::BatteryReading wiredBattery = readBattery(wiredNode);
    CHECK(!wiredBattery.available);
    CHECK(!wiredBattery.charging);
    CHECK(wiredBattery.status == protocol::BatteryStatus::Wired);
    CHECK(wiredBattery.percent == -1);
    CHECK(fake->openCalls.load() == 0);

    UsbSession session;
    CHECK(session.open(wiredLocation, protocol::kControlInterface) == OpenStatus::Ok);
    CHECK(session.isOpen());
    CHECK(fake->openCalls.load() == 1);
    session.close();
    CHECK(!session.isOpen());
    CHECK(fake->closeCalls.load() == 1);
}

void testReceiverRoundTrip()
{
    using namespace r1::hardware;
    using Bytes = std::vector<uint8_t>;
    const QString node = QStringLiteral("/simulated/r1");
    SeamGuard guard;
    uint16_t pid = protocol::kPidWireless;
    setUsbLocationResolverForTests([&](const QString &) {
        return UsbLocation{0x1d57, pid, 1, 1};
    });
    // Real receiver contents, including the user's custom third stage.
    const auto bytes = [](const char *hex) {
        const auto raw = QByteArray::fromHex(hex);
        return Bytes(raw.begin(), raw.end());
    };
    std::map<int, Bytes> reports{
        {4, bytes("04380100003f2020121c254b75800000000000000000000003ff000000ff000000ffffff0000ffffff00ffff4000ffffff020f4a00000000")},
        {5, bytes("050f01000158000000020500600000")},
        {6, bytes("06090108f700000000")}
    };
    reports[4][55] = 0x73; // synthetic trailing byte outside the checksum
    int pending = 0, query = 0;
    bool corrupt = false;
    Bytes sent;
    auto transport = std::make_shared<UsbTestTransport>();
    transport->open = [](const UsbLocation &, uint8_t iface) {
        return iface == 2 ? OpenStatus::Ok : OpenStatus::InterfaceUnavailable;
    };
    transport->sendFeatureReport = [&](uint16_t id, const uint8_t *data, size_t n) {
        CHECK(id == (0x300 | data[0]));
        if (id == protocol::kReportIdQueryPrep) {
            query = data[1];
            CHECK(data[2] == reports.at(query).size());
            return n == 8 && reports.count(query) && data[2] == reports.at(query).size();
        }
        pending = data[0];
        sent.push_back(data[0]);
        if (pending != 12)
            reports.at(pending).assign(data, data + n);
        if (pending == 4 && corrupt) {
            reports[4].back() ^= 1;
            corrupt = false;
        }
        return true;
    };
    transport->getFeatureReport = [&](uint16_t id, uint8_t *out, size_t n, int) {
        if (id == protocol::kReportIdQueryPrep) {
            out[0] = 0xa0;
            out[1] = 1;
            return true;
        }
        if (id != (0x300 | query) || n != reports.at(query).size())
            return false;
        std::copy(reports.at(query).begin(), reports.at(query).end(), out);
        return true;
    };
    transport->readInterrupt = [&](uint8_t ep, uint8_t *out, int, int, int &count) {
        CHECK(ep == 0x83);
        if (!pending)
            return InterruptStatus::Timeout;
        const Bytes ack{3, 0x10, 0x50, 0, static_cast<uint8_t>(pending)};
        std::copy(ack.begin(), ack.end(), out);
        count = 5;
        pending = 0;
        return InterruptStatus::Data;
    };
    setUsbTestTransportForTests(transport);
    CHECK(readBattery(node).status == protocol::BatteryStatus::Timeout);
    const auto ackReader = transport->readInterrupt;
    int frames = 0;
    transport->readInterrupt = [&](uint8_t ep, uint8_t *out, int, int, int &count) {
        CHECK(ep == 0x83);
        const Bytes packet = frames++ == 0 ? Bytes{3,16,64,3,8} : Bytes{3,16,96,8,0};
        std::copy(packet.begin(), packet.end(), out);
        count = 5;
        return InterruptStatus::Data;
    };
    const auto sample = readBattery(node);
    CHECK(frames == 2 && sample.available && sample.receivedMs > 0);
    CHECK(sample.percent == 80 && sample.charging && sample.chargeKnown);
    transport->readInterrupt = ackReader;
    auto read = readSettings(node);
    CHECK(read.ok());
    if (!read.ok())
        return;
    auto current = read.snapshot->settings;
    CHECK(current.activeStage == 3 && current.dpiStages[2] == 1600);
    auto stale = current;
    stale.activeStage = 2;
    CHECK(applySettings(node, stale, 0, &stale) == ApplyResult::DeviceStateChanged);
    CHECK(sent.empty());
    for (int flags : {1, 3, 2, 0}) {
        auto next = current;
        next.angleSnap = flags & 1;
        next.rippleControl = flags & 2;
        sent.clear();
        CHECK(applySettings(node, next, 0, &current) == ApplyResult::Ok);
        CHECK(sent == Bytes({12, 4, 5, 6}));
        CHECK(reports[4][3] == (flags & 1));
        CHECK(reports[4][4] == (flags >> 1));
        CHECK(reports[4][55] == 0x73);
        current = next;
    }
    const auto original = reports;
    corrupt = true;
    CHECK(applySettings(node, stale) == ApplyResult::RolledBack);
    CHECK(reports == original);
    sent.clear();
    reports[4][50] ^= 1;
    CHECK(applySettings(node, stale) == ApplyResult::ReadbackFailed);
    CHECK(sent.empty());
    reports = original;
    pid = protocol::kPidWired;
    reports[4].resize(52);
    reports[5].resize(13);
    CHECK(applySettings(node, stale) == ApplyResult::SnapshotFormatInvalid);
    CHECK(sent.empty());
    reports[4][1] = 52;
    reports[5][1] = 13;
    CHECK(applySettings(node, stale, 0, &current) == ApplyResult::Ok);
    CHECK(sent == Bytes({12, 4, 5, 6}));
    CHECK(reports[4][24] == 2);
    const auto wired = reports;
    corrupt = true;
    CHECK(applySettings(node, current) == ApplyResult::RolledBack);
    CHECK(reports == wired);
}

// Directly exercises the headless helper's final guard and its user-facing
// messages. The guard is the exact function apply_settings.cpp calls after
// discovery, so this covers the CLI decision without spawning a helper or
// touching a device.
void testCliAuthorizationGuard()
{
    using namespace r1::cli;
    using namespace r1::hardware;

    const QString missing = missingDeviceMessage();
    CHECK(missing.contains(QStringLiteral("1d57:fa55")));
    CHECK(missing.contains(QStringLiteral("1d57:fa60")));
    CHECK(missing.contains(QStringLiteral("1d57:fa61")));

    const QString path = QStringLiteral("/dev/input/mouse-test");
    const QString refused = unauthorizedDeviceMessage(path);
    CHECK(refused.contains(path));
    CHECK(refused.contains(QStringLiteral("1d57:fa55")));

    InputDeviceInfo authorized = makeDevice(protocol::kAttackSharkVendorId,
                                            protocol::kPidWireless);
    authorized.devnode = path;
    CHECK(isAuthorizedDevicePath(path, {authorized}));
    CHECK(!isAuthorizedDevicePath(path, {}));
    CHECK(!isAuthorizedDevicePath(QStringLiteral("/dev/input/mouse-other"),
                                  {authorized}));

    InputDeviceInfo foreign = makeDevice(0x1c4f, 0x0084);
    foreign.devnode = path;
    CHECK(!isAuthorizedDevicePath(path, {foreign}));

    InputDeviceInfo unknownProduct = makeDevice(protocol::kAttackSharkVendorId, 0x1234);
    unknownProduct.devnode = path;
    CHECK(!isAuthorizedDevicePath(path, {unknownProduct}));
}

} // namespace

int main(int argc, char **argv)
{
    // These tests deliberately run without the global hardware gate so the
    // VID/PID authorization path is exercised on its own. Every hardware call
    // is given a simulated resolver and transport: no physical device is
    // discovered, opened or probed.
    qunsetenv("R1_TEST_DISABLE_HARDWARE");

    QCoreApplication application(argc, argv);

    testAuthorizationTable();
    testForeignDeviceIsRefusedWithoutGlobalGate();
    testAuthorizedDeviceUsesSimulatedTransport();
    testReceiverRoundTrip();
    testCliAuthorizationGuard();

    if (failures == 0)
        std::printf("ALL AUTHORIZATION TESTS PASSED\n");
    else
        std::printf("AUTHORIZATION TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
