#include "cli/cli_support.h"
#include "core/device_settings.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"
#include "hardware/protocol.h"
#include "hardware/usb_access_stats.h"
#include "hardware/usb_transport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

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

// The whole authorization table, including the devices that are common on a
// desktop and must never be written to: USB hubs, a Synaptics touchpad, an
// unrelated keyboard/mouse combo and an Attack Shark vendor ID with an unknown
// product ID.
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

// Discovery without "Show All" must not list a device whose vendor matches but
// whose product is unknown: listing it would invite the user to press Apply.
void testDiscoverySkipsUnknownProducts()
{
    for (const InputDeviceInfo &device : r1::hardware::enumerateInputDevices(false)) {
        if (!r1::hardware::isAuthorizedDevice(device)) {
            std::printf("FAIL: default discovery listed %s (%04x:%04x)\n",
                        device.devnode.toUtf8().constData(),
                        device.vendorId, device.productId);
            ++failures;
        }
    }
}

// A real, non-Attack-Shark input node on this machine, if there is one. The
// suite must still pass on machines (and CI runners) without such a device.
QString findForeignUsbInputNode(UsbLocation &locationOut)
{
    QDir input(QStringLiteral("/dev/input"));
    const QStringList nodes = input.entryList(
        {QStringLiteral("mouse*"), QStringLiteral("event*")}, QDir::System | QDir::Files);
    for (const QString &name : nodes) {
        const QString path = input.filePath(name);
        const std::optional<UsbLocation> location = r1::hardware::resolveUsbLocation(path);
        if (!location || r1::hardware::isAuthorizedDevice(*location))
            continue;
        locationOut = *location;
        return path;
    }
    return {};
}

// The core requirement of this change: a foreign device path must be refused
// before the USB layer is touched at all. The counters are the proof, because
// they are incremented by libusb_open()/libusb_claim_interface() themselves.
void testForeignDeviceIsNeverOpened()
{
    // A nonexistent path and a real foreign node (when present) both have to be
    // refused without opening anything.
    r1::hardware::usb_stats::resetCounters();
    r1::core::DeviceSettings settings;
    CHECK(r1::hardware::applySettings(QStringLiteral("/nonexistent/r1"), settings)
          == r1::hardware::ApplyResult::DeviceResolutionFailed);
    CHECK(!r1::hardware::readBattery(QStringLiteral("/nonexistent/r1")).available);
    CHECK(r1::hardware::usb_stats::counters().openAttempts == 0);
    CHECK(r1::hardware::usb_stats::counters().interfacesClaimed == 0);

    UsbLocation foreignLocation;
    const QString foreignNode = findForeignUsbInputNode(foreignLocation);
    if (foreignNode.isEmpty()) {
        std::printf("NOTE: no foreign USB input device on this machine; "
                    "the real-device guard test was skipped.\n");
        return;
    }

    std::printf("Foreign device under test: %s (%04x:%04x)\n",
                foreignNode.toUtf8().constData(),
                foreignLocation.vendorId, foreignLocation.productId);

    r1::hardware::usb_stats::resetCounters();
    const r1::hardware::ApplyResult result =
        r1::hardware::applySettings(foreignNode, settings);
    CHECK(result == r1::hardware::ApplyResult::UnsupportedDevice);
    CHECK(!r1::hardware::describeApplyResult(result).isEmpty());
    CHECK(r1::hardware::describeApplyResult(result)
              .contains(QStringLiteral("1d57"), Qt::CaseInsensitive));

    // Nothing was opened and no interface was claimed: the kernel driver of the
    // foreign device was never detached.
    const r1::hardware::usb_stats::Counters afterApply =
        r1::hardware::usb_stats::counters();
    CHECK(afterApply.openAttempts == 0);
    CHECK(afterApply.interfacesClaimed == 0);

    // The 60-second battery refresh must not open it either.
    r1::hardware::usb_stats::resetCounters();
    CHECK(!r1::hardware::readBattery(foreignNode).available);
    const r1::hardware::usb_stats::Counters afterBattery =
        r1::hardware::usb_stats::counters();
    CHECK(afterBattery.openAttempts == 0);
    CHECK(afterBattery.interfacesClaimed == 0);

    // "Read from mouse" uses the same guard: a foreign device must not be
    // opened to read its (non-existent) Attack Shark configuration.
    r1::hardware::usb_stats::resetCounters();
    const r1::hardware::ReadResult foreignRead =
        r1::hardware::readSettings(foreignNode);
    CHECK(!foreignRead.ok());
    CHECK(!foreignRead.snapshot.has_value());
    CHECK(foreignRead.status == r1::hardware::ReadStatus::UnsupportedDevice);
    const r1::hardware::usb_stats::Counters afterRead =
        r1::hardware::usb_stats::counters();
    CHECK(afterRead.openAttempts == 0);
    CHECK(afterRead.interfacesClaimed == 0);

    // Defence in depth: even if a caller resolves the location itself and hands
    // it straight to the transport, the transport refuses to open it.
    r1::hardware::usb_stats::resetCounters();
    r1::hardware::UsbSession session;
    const r1::hardware::OpenStatus opened =
        session.open(foreignLocation, r1::hardware::protocol::kControlInterface);
    CHECK(opened == r1::hardware::OpenStatus::DeviceUnavailable);
    CHECK(!session.isOpen());
    const r1::hardware::usb_stats::Counters afterDirect =
        r1::hardware::usb_stats::counters();
    CHECK(afterDirect.openAttempts == 0);
    CHECK(afterDirect.interfacesClaimed == 0);
}

// An authorized location that does not exist on the bus must fail as "device
// unavailable" rather than as "unsupported", so the messages stay meaningful.
void testAuthorizedButAbsentDevice()
{
    r1::hardware::usb_stats::resetCounters();
    r1::hardware::UsbSession session;
    const UsbLocation absent{r1::hardware::protocol::kAttackSharkVendorId,
                             r1::hardware::protocol::kPidWireless, 0xfe, 0xfe};
    const r1::hardware::OpenStatus status =
        session.open(absent, r1::hardware::protocol::kControlInterface);
    // The bus/address pair does not exist, so no descriptor ever matches and
    // libusb_open() is not reached.
    CHECK(status != r1::hardware::OpenStatus::Ok);
    CHECK(r1::hardware::usb_stats::counters().openAttempts == 0);
    CHECK(r1::hardware::usb_stats::counters().interfacesClaimed == 0);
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
    // The default suite is hardware-isolated even when run directly, not only
    // under CTest, so no test can open libusb or a real input node.
    qputenv("R1_TEST_DISABLE_HARDWARE", "1");

    QCoreApplication application(argc, argv);

    testAuthorizationTable();
    testDiscoverySkipsUnknownProducts();
    testForeignDeviceIsNeverOpened();
    testAuthorizedButAbsentDevice();
    testCliAuthorizationGuard();

    if (failures == 0)
        std::printf("ALL AUTHORIZATION TESTS PASSED\n");
    else
        std::printf("AUTHORIZATION TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
