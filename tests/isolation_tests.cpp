#include "core/device_settings.h"
#include "hardware/device_discovery.h"
#include "hardware/mouse_controller.h"
#include "hardware/protocol.h"
#include "hardware/test_isolation.h"
#include "hardware/usb_access_stats.h"
#include "hardware/usb_transport.h"

#include <QCoreApplication>

#include <atomic>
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

std::shared_ptr<std::atomic<int>> installFakeSeams()
{
    using namespace r1::hardware;
    const auto openCalls = std::make_shared<std::atomic<int>>(0);
    auto transport = std::make_shared<UsbTestTransport>();
    transport->open = [openCalls](const UsbLocation &, uint8_t) {
        ++(*openCalls);
        return OpenStatus::Ok;
    };
    transport->close = []() {};
    transport->sendFeatureReport =
        [](uint16_t, const uint8_t *, std::size_t) { return true; };
    transport->getFeatureReport =
        [](uint16_t, uint8_t *, std::size_t, int) { return false; };
    transport->readInterrupt =
        [](uint8_t, uint8_t *, int, int, int &bytesRead) {
            bytesRead = 0;
            return InterruptStatus::Error;
        };
    setUsbTestTransportForTests(transport);
    setUsbLocationResolverForTests(
        [](const QString &) -> std::optional<UsbLocation> {
            return UsbLocation{protocol::kAttackSharkVendorId,
                               protocol::kPidWireless, 3, 19};
        });
    return openCalls;
}

void clearFakeSeams()
{
    r1::hardware::setUsbLocationResolverForTests({});
    r1::hardware::setUsbTestTransportForTests(nullptr);
}

// Isolation is a separate concern from VID/PID authorization: with the global
// test gate active, even an authorized location supplied by a seam must not
// resolve, enumerate or reach a transport.
void testHardwareGateIsolatesEveryBackend()
{
    using namespace r1::hardware;
    CHECK(hardwareDisabledForTests());

    CHECK(enumerateInputDevices(false).isEmpty());
    CHECK(enumerateInputDevices(true).isEmpty());
    CHECK(findPreferredAttackSharkDevice().isEmpty());

    const auto fakeOpenCalls = installFakeSeams();
    usb_stats::resetCounters();

    const QString simulatedNode = QStringLiteral("/dev/input/mouse-gated-sim");
    CHECK(!resolveUsbLocation(simulatedNode).has_value());
    CHECK(applySettings(simulatedNode, r1::core::DeviceSettings{})
          == ApplyResult::DeviceResolutionFailed);
    CHECK(!readBattery(simulatedNode).available);
    const ReadResult read = readSettings(simulatedNode);
    CHECK(!read.ok());
    CHECK(!read.snapshot.has_value());
    CHECK(read.status == ReadStatus::DeviceResolutionFailed);

    const UsbLocation authorized{protocol::kAttackSharkVendorId,
                                 protocol::kPidWireless, 3, 19};
    const UsbLocation foreign{0x1c4f, 0x0084, 3, 7};
    UsbSession session;
    CHECK(session.open(authorized, protocol::kControlInterface)
          == OpenStatus::DeviceUnavailable);
    CHECK(!session.isOpen());
    CHECK(session.open(foreign, protocol::kControlInterface)
          == OpenStatus::DeviceUnavailable);
    CHECK(!session.isOpen());
    CHECK(fakeOpenCalls->load() == 0);
    CHECK(usb_stats::counters().openAttempts == 0);
    CHECK(usb_stats::counters().interfacesClaimed == 0);

    clearFakeSeams();
}

} // namespace

int main(int argc, char **argv)
{
    // The isolation test always runs with the gate closed, even when invoked
    // directly outside CTest.
    qputenv("R1_TEST_DISABLE_HARDWARE", "1");

    QCoreApplication application(argc, argv);

    testHardwareGateIsolatesEveryBackend();
    clearFakeSeams();

    if (failures == 0)
        std::printf("ALL HARDWARE ISOLATION TESTS PASSED\n");
    else
        std::printf("HARDWARE ISOLATION TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
