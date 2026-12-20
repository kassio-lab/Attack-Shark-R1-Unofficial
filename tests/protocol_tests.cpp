#include "core/device_settings.h"
#include "hardware/mouse_controller.h"
#include "hardware/protocol.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::printf("FAIL: %s (line %d)\n", #condition, __LINE__); \
            ++failures; \
        } \
    } while (0)

int checksum(const std::vector<uint8_t> &report, int first, int last)
{
    int sum = 0;
    for (int i = first; i <= last; ++i)
        sum += report[static_cast<size_t>(i)];
    return sum & 0xffff;
}

void testPollingReports()
{
    const std::vector<std::vector<uint8_t>> expected = {
        {0x06, 0x09, 0x01, 0x08, 0xF7, 0x00, 0x00, 0x00, 0x00},
        {0x06, 0x09, 0x01, 0x04, 0xFB, 0x00, 0x00, 0x00, 0x00},
        {0x06, 0x09, 0x01, 0x02, 0xFD, 0x00, 0x00, 0x00, 0x00},
        {0x06, 0x09, 0x01, 0x01, 0xFE, 0x00, 0x00, 0x00, 0x00},
    };
    for (int index = 0; index < 4; ++index)
        CHECK(r1::hardware::protocol::buildPollingReport(index) == expected[index]);
}

void testConfigReport()
{
    auto checkReport = [](int colorMode, int sleepMinutes, int deepSleepMinutes,
                          int keyResponseMs, bool wired) {
        const auto report = r1::hardware::protocol::buildConfigReport(
            colorMode, sleepMinutes, deepSleepMinutes, keyResponseMs, wired);
        CHECK(report.size() == (wired ? 13u : 15u));
        CHECK(report[0] == 0x05);
        CHECK(report[1] == (wired ? 0x0D : 0x0F));
        CHECK(report[2] == 0x01);
        CHECK(report[4] == static_cast<uint8_t>((deepSleepMinutes & 0xF0) | 1));
        CHECK(report[5] == static_cast<uint8_t>(((deepSleepMinutes & 0x0F) << 4) | 8));
        CHECK(report[9] == static_cast<uint8_t>(sleepMinutes * 2));
        CHECK(report[10] == static_cast<uint8_t>(keyResponseMs / 2));
        CHECK(report[11] == static_cast<uint8_t>((checksum(report, 3, 10) >> 8) & 0xff));
        CHECK(report[12] == static_cast<uint8_t>(checksum(report, 3, 10) & 0xff));
        if (!wired) {
            CHECK(report[13] == 0x00);
            CHECK(report[14] == 0x00);
        }
    };

    const auto disabled = r1::hardware::protocol::buildConfigReport(0, 12, 37, 12, true);
    CHECK(disabled[3] == 0x00);
    CHECK(disabled[8] == 0x00);
    const auto breathing = r1::hardware::protocol::buildConfigReport(1, 1, 5, 4, false);
    CHECK(breathing[3] == 0x20);
    CHECK(breathing[8] == 0xFF);
    const auto neon = r1::hardware::protocol::buildConfigReport(2, 30, 40, 50, true);
    CHECK(neon[3] == 0x30);
    const auto colorBreathing = r1::hardware::protocol::buildConfigReport(3, 5, 15, 8, false);
    CHECK(colorBreathing[3] == 0x40);

    checkReport(0, 12, 37, 12, true);
    checkReport(1, 1, 5, 4, false);
    checkReport(2, 30, 40, 50, true);
    checkReport(3, 5, 15, 8, false);
}

void testDpiCodec()
{
    CHECK(r1::hardware::protocol::encodeDpi(0) == 0x01);
    CHECK(r1::hardware::protocol::encodeDpi(50) == 0x01);
    CHECK(r1::hardware::protocol::encodeDpi(300) == 0x06);
    CHECK(r1::hardware::protocol::encodeDpi(350) == 0x08);
    CHECK(r1::hardware::protocol::encodeDpi(800) == 0x12);
    CHECK(r1::hardware::protocol::encodeDpi(1200) == 0x1c);
    CHECK(r1::hardware::protocol::encodeDpi(2400) == 0x38);
    CHECK(r1::hardware::protocol::encodeDpi(3200) == 0x4b);
    CHECK(r1::hardware::protocol::encodeDpi(5000) == 0x75);
    CHECK(r1::hardware::protocol::encodeDpi(10000) == 0xeb);
    CHECK(r1::hardware::protocol::encodeDpi(10100) == 0x76);
    CHECK(r1::hardware::protocol::encodeDpi(12000) == 0x8d);
    CHECK(r1::hardware::protocol::encodeDpi(12001) == 0x8e);
    CHECK(r1::hardware::protocol::encodeDpi(20000) == 0xeb);
    CHECK(r1::hardware::protocol::encodeDpi(20100) == 0xeb);
    CHECK(r1::hardware::protocol::encodeDpi(20200) == 0x76);
    CHECK(r1::hardware::protocol::encodeDpi(22000) == 0x81);
    CHECK(r1::hardware::protocol::encodeDpi(22001) == 0x00);
}

void testDpiReport()
{
    r1::core::DeviceSettings settings;
    const auto report = r1::hardware::protocol::buildDpiReport(settings, false);
    CHECK(report.size() == 56u);
    CHECK(report[0] == 0x04);
    CHECK(report[1] == 0x38);
    CHECK(report[2] == 0x01);
    CHECK(report[3] == 0x01);
    CHECK(report[4] == 0x01);
    CHECK(report[5] == 0x3f);
    CHECK(report[6] == 0x20);
    CHECK(report[7] == 0x20);
    CHECK(report[8] == 0x12);
    CHECK(report[9] == 0x1c);
    CHECK(report[10] == 0x38);
    CHECK(report[11] == 0x4b);
    CHECK(report[12] == 0x75);
    CHECK(report[13] == 0x81);
    CHECK(report[16] == 0x00);
    CHECK(report[17] == 0x00);
    CHECK(report[18] == 0x00);
    CHECK(report[19] == 0x00);
    CHECK(report[20] == 0x00);
    CHECK(report[21] == 0x00);
    CHECK(report[24] == 0x02);
    CHECK(report[25] == 0xff);
    CHECK(report[49] == 0x02);
    CHECK(report[50] == static_cast<uint8_t>((checksum(report, 3, 49) >> 8) & 0xff));
    CHECK(report[51] == static_cast<uint8_t>(checksum(report, 3, 49) & 0xff));

    const auto wired = r1::hardware::protocol::buildDpiReport(settings, true);
    CHECK(wired.size() == 52u);
    CHECK(wired[1] == 0x34);
    CHECK(wired[50] == report[50]);
    CHECK(wired[51] == report[51]);

    settings.dpiStages = {10000, 10100, 12000, 12001, 20100, 22000};
    settings.activeStage = 6;
    const auto special = r1::hardware::protocol::buildDpiReport(settings, false);
    CHECK(special[6] == 0x38);
    CHECK(special[7] == 0x38);
    CHECK(special[8] == 0xeb);
    CHECK(special[9] == 0x76);
    CHECK(special[10] == 0x8d);
    CHECK(special[11] == 0x8e);
    CHECK(special[12] == 0xeb);
    CHECK(special[13] == 0x81);
    CHECK(special[16] == 0x00);
    CHECK(special[17] == 0x01);
    CHECK(special[18] == 0x01);
    CHECK(special[19] == 0x00);
    CHECK(special[20] == 0x00);
    CHECK(special[21] == 0x00);
    CHECK(special[24] == 0x06);
}

void testBatteryFrames()
{
    using r1::hardware::protocol::decodeBatteryFrame;

    const uint8_t x11[] = {0x03, 0x55, 0x40, 0x01, 100};
    const auto x11Reading = decodeBatteryFrame(x11, 5);
    CHECK(x11Reading.has_value());
    CHECK(x11Reading->available);
    CHECK(!x11Reading->charging);
    CHECK(x11Reading->percent == 100);

    const uint8_t x11Invalid[] = {0x03, 0x55, 0x40, 0x01, 101};
    CHECK(!decodeBatteryFrame(x11Invalid, 5).has_value());

    const uint8_t r1OnBattery[] = {0x03, 0x10, 0x40, 0x01, 8};
    const auto onBattery = decodeBatteryFrame(r1OnBattery, 5);
    CHECK(onBattery.has_value());
    CHECK(onBattery->percent == 80);
    CHECK(!onBattery->charging);

    const uint8_t r1Full[] = {0x03, 0x10, 0x40, 0x02, 5};
    const auto full = decodeBatteryFrame(r1Full, 5);
    CHECK(full.has_value());
    CHECK(full->percent == 100);
    CHECK(!full->charging);

    const uint8_t r1Charging[] = {0x03, 0x10, 0x40, 0x03, 6};
    const auto charging = decodeBatteryFrame(r1Charging, 5);
    CHECK(charging.has_value());
    CHECK(charging->percent == 60);
    CHECK(charging->charging);

    const uint8_t r1InvalidLevel[] = {0x03, 0x10, 0x40, 0x01, 11};
    CHECK(!decodeBatteryFrame(r1InvalidLevel, 5).has_value());

    const uint8_t r1LevelFrame[] = {0x03, 0x10, 0x60, 7, 0};
    const auto level = decodeBatteryFrame(r1LevelFrame, 5);
    CHECK(level.has_value());
    CHECK(level->percent == 70);
    CHECK(!level->charging);

    const uint8_t r1LevelZero[] = {0x03, 0x10, 0x60, 0, 0};
    CHECK(!decodeBatteryFrame(r1LevelZero, 5).has_value());

    const uint8_t unknown[] = {0x03, 0x10, 0x50, 1, 2};
    CHECK(!decodeBatteryFrame(unknown, 5).has_value());
    CHECK(!decodeBatteryFrame(nullptr, 0).has_value());
}

void testControllerErrorPaths()
{
    r1::core::DeviceSettings invalid;
    invalid.keyResponseMs = 5;
    CHECK(r1::hardware::applySettings(QStringLiteral("/nonexistent/r1"), invalid)
          == r1::hardware::ApplyResult::InvalidSettings);

    r1::core::DeviceSettings valid;
    CHECK(r1::hardware::applySettings(QStringLiteral("/nonexistent/r1"), valid)
          == r1::hardware::ApplyResult::DeviceResolutionFailed);
    CHECK(!r1::hardware::readBattery(QStringLiteral("/nonexistent/r1")).available);
}

// Every apply result must have a human-readable description, because both the
// GUI and the headless helper show it to the user instead of a numeric code.
void testApplyResultDescriptions()
{
    using r1::hardware::ApplyResult;
    const ApplyResult results[] = {
        ApplyResult::Ok,
        ApplyResult::InvalidSettings,
        ApplyResult::BackendInitializationFailed,
        ApplyResult::DeviceResolutionFailed,
        ApplyResult::DeviceBusy,
        ApplyResult::TransferFailed,
    };
    for (ApplyResult result : results) {
        const QString text = r1::hardware::describeApplyResult(result);
        CHECK(!text.isEmpty());
        CHECK(text != QStringLiteral("Unknown error"));
    }

    // The busy message has to tell the user what to do, not just that it failed.
    const QString busy = r1::hardware::describeApplyResult(ApplyResult::DeviceBusy);
    CHECK(busy.contains(QStringLiteral("another"), Qt::CaseInsensitive));
}

} // namespace

int main()
{
    testPollingReports();
    testConfigReport();
    testDpiCodec();
    testDpiReport();
    testBatteryFrames();
    testControllerErrorPaths();
    testApplyResultDescriptions();

    if (failures == 0)
        std::printf("ALL PROTOCOL TESTS PASSED\n");
    else
        std::printf("PROTOCOL TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}