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

void updateConfigChecksum(std::vector<uint8_t> &report)
{
    const int sum = checksum(report, 3, 10);
    report[11] = static_cast<uint8_t>((sum >> 8) & 0xff);
    report[12] = static_cast<uint8_t>(sum & 0xff);
}

void updateDpiChecksum(std::vector<uint8_t> &report)
{
    const int sum = checksum(report, 3, 49);
    report[50] = static_cast<uint8_t>((sum >> 8) & 0xff);
    report[51] = static_cast<uint8_t>(sum & 0xff);
}

std::vector<uint8_t> rawConfigReport(int colorModeNibble, int sleepHalfMinutes,
                                     int deepSleepMinutes, int keyResponseMs,
                                     bool wired)
{
    using namespace r1::hardware::protocol;
    auto report = buildConfigReport(0, 1, deepSleepMinutes, keyResponseMs, wired);
    report[3] = static_cast<uint8_t>((colorModeNibble & 0x0F) << 4);
    report[8] = colorModeNibble == 0 ? 0x00 : 0xFF;
    report[9] = static_cast<uint8_t>(sleepHalfMinutes);
    updateConfigChecksum(report);
    return report;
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

    // UI index -> firmware nibble mapping is what the verification compares.
    CHECK(r1::hardware::protocol::colorModeNibble(0) == 0x00);
    CHECK(r1::hardware::protocol::colorModeNibble(1) == 0x02);
    CHECK(r1::hardware::protocol::colorModeNibble(2) == 0x03);
    CHECK(r1::hardware::protocol::colorModeNibble(3) == 0x04);

    checkReport(0, 12, 37, 12, true);
    checkReport(1, 1, 5, 4, false);
    checkReport(2, 30, 41, 50, true);
    checkReport(3, 5, 60, 8, false);
}

void testPreservedRawConfigValues()
{
    using namespace r1::hardware::protocol;

    r1::core::DeviceSettings preserved;
    preserved.colorMode = 0;
    preserved.preservedColorModeNibble = 0x01; // Static, no UI entry
    preserved.sleepMinutes = 1;
    preserved.preservedSleepHalfMinutes = 3; // 1.5 min, odd half-minute
    preserved.deepSleepMinutes = 55;
    preserved.keyResponseMs = 8;

    CHECK(effectiveColorModeNibble(preserved) == 0x01);
    CHECK(effectiveSleepHalfMinutes(preserved) == 3);
    const auto report = buildConfigReport(preserved, false);
    CHECK(report.size() == 15u);
    CHECK(report[3] == 0x10);
    CHECK(report[8] == 0xFF);
    CHECK(report[9] == 0x03);
    CHECK(report[4] == static_cast<uint8_t>((55 & 0xF0) | 1));
    CHECK(report[5] == static_cast<uint8_t>(((55 & 0x0F) << 4) | 8));

    const auto decoded = decodeConfigReport(report.data(), static_cast<int>(report.size()));
    CHECK(decoded.has_value());
    if (decoded) {
        CHECK(decoded->colorModeNibble == 0x01);
        CHECK(decoded->colorMode == -1);
        CHECK(decoded->sleepHalfMinutes == 3);
        CHECK(decoded->deepSleepMinutes == 55);
        CHECK(decoded->keyResponseMs == 8);
    }

    // Changing another setting (polling/DPI) must not disturb the preserved raw
    // lighting nibble or odd sleep value.
    r1::core::DeviceSettings other = preserved;
    other.pollingRate = 3;
    other.dpiStages = {1000, 2000, 3000, 4000, 5000, 6000};
    CHECK(buildConfigReport(other, false) == report);

    // Explicitly selecting a representable lighting mode and a whole-minute
    // sleep value drops the preserved overrides.
    r1::core::DeviceSettings explicitChoice = preserved;
    explicitChoice.preservedColorModeNibble = -1;
    explicitChoice.colorMode = 2; // Neon
    explicitChoice.preservedSleepHalfMinutes = -1;
    explicitChoice.sleepMinutes = 7;
    const auto explicitReport = buildConfigReport(explicitChoice, true);
    CHECK(explicitReport[3] == 0x30);
    CHECK(explicitReport[8] == 0xFF);
    CHECK(explicitReport[9] == 14);
    CHECK(explicitReport[9] == static_cast<uint8_t>(7 * 2));

    // Firmware-only modes StaticDpi (5) and BreathingDpi (6) round-trip too.
    for (int nibble : {0x01, 0x05, 0x06}) {
        const auto raw = rawConfigReport(nibble, 5, 60, 10, false);
        const auto state = decodeConfigReport(raw.data(), static_cast<int>(raw.size()));
        CHECK(state.has_value());
        if (state) {
            CHECK(state->colorMode == -1);
            CHECK(state->colorModeNibble == nibble);
            CHECK(state->sleepHalfMinutes == 5);
            CHECK(state->deepSleepMinutes == 60);
        }
    }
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
    CHECK(r1::hardware::protocol::encodeDpi(12100) == 0x8e);
    CHECK(r1::hardware::protocol::encodeDpi(20000) == 0xeb);
    CHECK(r1::hardware::protocol::encodeDpi(20100) == 0xeb);
    CHECK(r1::hardware::protocol::encodeDpi(20200) == 0x76);
    CHECK(r1::hardware::protocol::encodeDpi(22000) == 0x81);
    CHECK(r1::hardware::protocol::encodeDpi(22001) == 0x00);
}

// Off-grid values must encode exactly like the grid value they are snapped to,
// so a value shown in the UI is always the value the mouse receives. The 320
// points of the grid are the only values the sensor can represent.
void testDpiGridSnapping()
{
    using r1::core::snapDpiToSupportedGrid;
    using r1::hardware::protocol::encodeDpi;

    CHECK(snapDpiToSupportedGrid(1) == 50);
    CHECK(snapDpiToSupportedGrid(49) == 50);
    CHECK(snapDpiToSupportedGrid(50) == 50);
    CHECK(snapDpiToSupportedGrid(51) == 50);
    CHECK(snapDpiToSupportedGrid(99) == 50);
    CHECK(snapDpiToSupportedGrid(100) == 100);
    CHECK(snapDpiToSupportedGrid(101) == 100);
    CHECK(snapDpiToSupportedGrid(10049) == 10000);
    CHECK(snapDpiToSupportedGrid(10050) == 10000);
    CHECK(snapDpiToSupportedGrid(10100) == 10100);
    CHECK(snapDpiToSupportedGrid(10101) == 10100);
    CHECK(snapDpiToSupportedGrid(12001) == 12000);
    CHECK(snapDpiToSupportedGrid(12099) == 12000);
    CHECK(snapDpiToSupportedGrid(12100) == 12100);
    CHECK(snapDpiToSupportedGrid(20150) == 20100);
    CHECK(snapDpiToSupportedGrid(21999) == 21900);
    CHECK(snapDpiToSupportedGrid(22000) == 22000);
    CHECK(snapDpiToSupportedGrid(22001) == 22000);
    CHECK(snapDpiToSupportedGrid(-5) == 50);

    // Values just off the grid collapse onto their snapped neighbour.
    CHECK(encodeDpi(51) == encodeDpi(50));
    CHECK(encodeDpi(10049) == encodeDpi(10000));
    CHECK(encodeDpi(12001) == encodeDpi(12000));
    CHECK(encodeDpi(12001) == 0x8d);
    CHECK(encodeDpi(21999) == encodeDpi(21900));

    // Exhaustive: for every DPI the UI can hold, the encoded byte is exactly the
    // byte of the snapped value, and the snapped value is on the grid.
    int offGridCalls = 0;
    for (int dpi = r1::core::kMinDpi; dpi <= r1::core::kMaxDpi; ++dpi) {
        const int snapped = snapDpiToSupportedGrid(dpi);
        if (snapped != dpi)
            ++offGridCalls;
        if (encodeDpi(dpi) != encodeDpi(snapped)) {
            std::printf("FAIL: encodeDpi(%d) != encodeDpi(%d)\n", dpi, snapped);
            ++failures;
            break;
        }
        const bool onGrid = snapped <= r1::core::kMaxLowResolutionDpi
                                ? snapped % r1::core::kLowResolutionDpiStep == 0
                                : snapped % r1::core::kHighResolutionDpiStep == 0;
        if (!onGrid) {
            std::printf("FAIL: snapDpiToSupportedGrid(%d) = %d is off-grid\n", dpi, snapped);
            ++failures;
            break;
        }
    }
    // Sanity check on the loop itself: most values are not on the grid.
    CHECK(offGridCalls > 20000);

    // The grid has exactly 320 points and each one encodes to a non-zero step.
    int gridPoints = 0;
    for (int dpi = r1::core::kMinDpi; dpi <= r1::core::kMaxDpi; ++dpi) {
        if (snapDpiToSupportedGrid(dpi) != dpi)
            continue;
        ++gridPoints;
        if (encodeDpi(dpi) == 0x00) {
            std::printf("FAIL: grid point %d encodes to 0x00\n", dpi);
            ++failures;
        }
    }
    CHECK(gridPoints == 320);

    // decodeDpi() is the inverse used by "Read from mouse": every grid value
    // round-trips to a value that re-encodes to the same register and flags.
    int decodeFailures = 0;
    for (int dpi = r1::core::kMinDpi; dpi <= r1::core::kMaxDpi; ++dpi) {
        if (snapDpiToSupportedGrid(dpi) != dpi)
            continue;
        const bool mid = dpi >= 10100 && dpi <= 12000;
        const bool over = dpi > 12000;
        const int decoded =
            r1::hardware::protocol::decodeDpi(encodeDpi(dpi), mid, over);
        if (decoded <= 0 || encodeDpi(decoded) != encodeDpi(dpi)
            || (decoded >= 10100 && decoded <= 12000) != mid
            || (decoded > 12000) != over) {
            if (decodeFailures < 3)
                std::printf("FAIL: decodeDpi(0x%02x, %d, %d) = %d for %d DPI\n",
                            encodeDpi(dpi), mid, over, decoded, dpi);
            ++decodeFailures;
        }
    }
    CHECK(decodeFailures == 0);

    // Known points, including registers shared by two high-range values (the
    // lower is returned) and the flag-disambiguated 0xeb.
    CHECK(r1::hardware::protocol::decodeDpi(0x01, false, false) == 50);
    CHECK(r1::hardware::protocol::decodeDpi(0x12, false, false) == 800);
    CHECK(r1::hardware::protocol::decodeDpi(0x75, false, false) == 5000);
    CHECK(r1::hardware::protocol::decodeDpi(0xeb, false, false) == 10000);
    CHECK(r1::hardware::protocol::decodeDpi(0xeb, false, true) == 20000);
    CHECK(r1::hardware::protocol::decodeDpi(0x76, true, false) == 10100);
    CHECK(r1::hardware::protocol::decodeDpi(0x76, false, true) == 20200);
    CHECK(r1::hardware::protocol::decodeDpi(0x8d, true, false) == 12000);
    CHECK(r1::hardware::protocol::decodeDpi(0x8e, false, true) == 12100);
    CHECK(r1::hardware::protocol::decodeDpi(0x81, false, true) == 22000);
    // A register shared by two ranges only decodes with the flags that belong
    // to a real encoded value; mismatched flags pick the other matching grid
    // point or nothing, never an invalid one.
    CHECK(encodeDpi(r1::hardware::protocol::decodeDpi(0x81, true, false)) == 0x81);
    // Unencodable bytes and the reserved zero byte are rejected.
    CHECK(r1::hardware::protocol::decodeDpi(0x00, false, false) == 0);
    CHECK(r1::hardware::protocol::decodeDpi(0xff, false, false) == 0);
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

    settings.dpiStages = {10000, 10100, 12000, 12100, 20100, 22000};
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

void testSyncPreamble()
{
    const auto wireless = r1::hardware::protocol::buildSyncPreambleReport(false);
    CHECK(wireless == std::vector<uint8_t>({0x0C, 0x0A, 0x01, 0xFE, 0x01, 0xFE,
                                             0x00, 0x00, 0x00, 0x00}));
    const auto wired = r1::hardware::protocol::buildSyncPreambleReport(true);
    CHECK(wired == std::vector<uint8_t>({0x0C, 0x0A, 0x01, 0xFE, 0x01, 0xFE}));
}

void testWriteAckDecoding()
{
    using r1::hardware::protocol::decodeWriteAckFrame;

    const uint8_t success[] = {0x03, 0x10, 0x50, 0x00, 0x04};
    const auto ok = decodeWriteAckFrame(success, 5);
    CHECK(ok.has_value());
    if (ok) {
        CHECK(ok->reportId == 0x04);
        CHECK(ok->success);
    }

    const uint8_t x11Tag[] = {0x03, 0x55, 0x50, 0x00, 0x06};
    const auto x11 = decodeWriteAckFrame(x11Tag, 5);
    CHECK(x11.has_value());
    if (x11) {
        CHECK(x11->reportId == 0x06);
        CHECK(x11->success);
    }

    const uint8_t rejected[] = {0x03, 0x10, 0x50, 0x01, 0x04};
    const auto bad = decodeWriteAckFrame(rejected, 5);
    CHECK(bad.has_value());
    if (bad) {
        CHECK(bad->reportId == 0x04);
        CHECK(!bad->success);
    }

    const uint8_t battery[] = {0x03, 0x10, 0x40, 0x01, 0x0A};
    CHECK(!decodeWriteAckFrame(battery, 5).has_value());
    const uint8_t unknownTag[] = {0x03, 0x20, 0x50, 0x00, 0x04};
    CHECK(!decodeWriteAckFrame(unknownTag, 5).has_value());
    CHECK(!decodeWriteAckFrame(success, 4).has_value());
    CHECK(!decodeWriteAckFrame(nullptr, 0).has_value());
}

void testQueryHandshake()
{
    using r1::hardware::protocol::buildQueryPrepReport;
    using r1::hardware::protocol::parseQueryReady;

    const auto prep = buildQueryPrepReport(0x04, 0x38, 0x01);
    const std::array<uint8_t, 8> expectedPrep{{0xA0, 0x04, 0x38, 0x00, 0x01, 0x00, 0x00, 0x00}};
    CHECK(prep == expectedPrep);
    const auto profilePrep = buildQueryPrepReport(0x0C, 0x0A, 0x00);
    const std::array<uint8_t, 8> expectedProfilePrep{{0xA0, 0x0C, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00}};
    CHECK(profilePrep == expectedProfilePrep);

    const uint8_t ready[] = {0xA0, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    const uint8_t notReady[] = {0xA0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    const uint8_t wrongId[] = {0xA1, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    CHECK(parseQueryReady(ready, 8));
    CHECK(!parseQueryReady(notReady, 8));
    CHECK(!parseQueryReady(wrongId, 8));
    CHECK(!parseQueryReady(ready, 1));
    CHECK(!parseQueryReady(nullptr, 0));
}

void testReadbackDecoders()
{
    using namespace r1::hardware::protocol;

    for (int index = 0; index < 4; ++index) {
        auto report = buildPollingReport(index);
        const auto decoded = decodePollingReport(report.data(), static_cast<int>(report.size()));
        CHECK(decoded.has_value());
        if (decoded)
            CHECK(*decoded == index);
        report[4] = static_cast<uint8_t>(report[4] ^ 0xFF);
        CHECK(!decodePollingReport(report.data(), static_cast<int>(report.size())).has_value());
    }
    const uint8_t badPolling[] = {0x06, 0x09, 0x01, 0x7F, 0x80};
    CHECK(!decodePollingReport(badPolling, 5).has_value());
    CHECK(!decodePollingReport(nullptr, 0).has_value());
    // Report 0x06 is 9 bytes and the trailing four bytes are fixed zero in
    // every hardware read-back; anything shorter or with non-zero tail bytes is
    // malformed.
    auto goodPolling = buildPollingReport(0);
    CHECK(!decodePollingReport(goodPolling.data(), 8).has_value());
    for (int i = 5; i < 9; ++i) {
        auto badTail = goodPolling;
        badTail[static_cast<size_t>(i)] = 0x01;
        CHECK(!decodePollingReport(badTail.data(), static_cast<int>(badTail.size()))
                   .has_value());
    }
    CHECK(!decodePollingReport(goodPolling.data(), static_cast<int>(goodPolling.size() - 1))
               .has_value());

    auto config = buildConfigReport(2, 7, 12, 16, false);
    const auto decodedConfig =
        decodeConfigReport(config.data(), static_cast<int>(config.size()));
    CHECK(decodedConfig.has_value());
    if (decodedConfig) {
        CHECK(decodedConfig->colorMode == 2);
        CHECK(decodedConfig->sleepHalfMinutes == 14);
        CHECK(decodedConfig->deepSleepMinutes == 12);
        CHECK(decodedConfig->keyResponseMs == 16);
    }
    for (int mode = 0; mode < 4; ++mode) {
        const auto each = buildConfigReport(mode, 3, 37, 8, mode % 2 == 0);
        const auto state = decodeConfigReport(each.data(), static_cast<int>(each.size()));
        CHECK(state.has_value());
        if (state) {
            CHECK(state->colorMode == mode);
            CHECK(state->sleepHalfMinutes == 6);
            CHECK(state->deepSleepMinutes == 37);
            CHECK(state->keyResponseMs == 8);
        }
    }
    auto badChecksum = config;
    badChecksum[12] = static_cast<uint8_t>(badChecksum[12] ^ 0x01);
    CHECK(!decodeConfigReport(badChecksum.data(), static_cast<int>(badChecksum.size())).has_value());
    // The firmware also stores lighting modes with no UI entry. Static (0x1) is
    // what the official R1 software uses, so it must decode instead of making a
    // read-back look corrupt.
    auto firmwareStatic = config;
    firmwareStatic[3] = 0x10;
    int sum = 0;
    for (int i = 3; i <= 10; ++i)
        sum += firmwareStatic[static_cast<size_t>(i)];
    firmwareStatic[11] = static_cast<uint8_t>((sum >> 8) & 0xff);
    firmwareStatic[12] = static_cast<uint8_t>(sum & 0xff);
    const auto staticState =
        decodeConfigReport(firmwareStatic.data(), static_cast<int>(firmwareStatic.size()));
    CHECK(staticState.has_value());
    if (staticState) {
        CHECK(staticState->colorModeNibble == 0x01);
        CHECK(staticState->colorMode == -1);
    }
    for (int nibble = 0; nibble <= 6; ++nibble) {
        auto each = config;
        each[3] = static_cast<uint8_t>(nibble << 4);
        int eachSum = 0;
        for (int i = 3; i <= 10; ++i)
            eachSum += each[static_cast<size_t>(i)];
        each[11] = static_cast<uint8_t>((eachSum >> 8) & 0xff);
        each[12] = static_cast<uint8_t>(eachSum & 0xff);
        const auto state = decodeConfigReport(each.data(), static_cast<int>(each.size()));
        CHECK(state.has_value());
        if (state)
            CHECK(state->colorModeNibble == nibble);
    }

    // Modes above the firmware's supported 0..6 range are still rejected.
    auto badMode = config;
    badMode[3] = 0x70;
    updateConfigChecksum(badMode);
    CHECK(!decodeConfigReport(badMode.data(), static_cast<int>(badMode.size())).has_value());
    CHECK(!decodeConfigReport(config.data(), 12).has_value());

    // Deep sleep is stored as 1..60 and must be decoded faithfully; values
    // outside that range (0 and 61/255) are rejected rather than clamped.
    for (int deep : {1, 41, 60}) {
        const auto raw = rawConfigReport(0x00, 2, deep, 8, false);
        const auto state = decodeConfigReport(raw.data(), static_cast<int>(raw.size()));
        CHECK(state.has_value());
        if (state)
            CHECK(state->deepSleepMinutes == deep);
    }
    for (int deep : {0, 61, 255}) {
        const auto raw = rawConfigReport(0x00, 2, deep, 8, false);
        CHECK(!decodeConfigReport(raw.data(), static_cast<int>(raw.size())).has_value());
    }
    // Sleep is stored in half-minutes, 1..60; odd values are valid firmware
    // values and must not be rejected or silently rounded.
    for (int halfMinutes : {1, 3, 7, 41, 59, 60}) {
        const auto raw = rawConfigReport(0x00, halfMinutes, 5, 8, false);
        const auto state = decodeConfigReport(raw.data(), static_cast<int>(raw.size()));
        CHECK(state.has_value());
        if (state)
            CHECK(state->sleepHalfMinutes == halfMinutes);
    }
    for (int halfMinutes : {0, 61, 255}) {
        const auto raw = rawConfigReport(0x00, halfMinutes, 5, 8, false);
        CHECK(!decodeConfigReport(raw.data(), static_cast<int>(raw.size())).has_value());
    }

    r1::core::DeviceSettings settings;
    auto dpiReport = buildDpiReport(settings, false);
    const auto decodedDpi =
        decodeDpiReport(dpiReport.data(), static_cast<int>(dpiReport.size()));
    CHECK(decodedDpi.has_value());
    if (decodedDpi) {
        CHECK(decodedDpi->angleSnap);
        CHECK(decodedDpi->rippleControl);
        CHECK(decodedDpi->enabledMask == 0x3F);
        CHECK(decodedDpi->over12kMask == 0x20);
        CHECK(decodedDpi->activeStage == 2);
        const std::array<uint8_t, 6> expectedRegisters{{0x12, 0x1C, 0x38, 0x4B, 0x75, 0x81}};
        CHECK(decodedDpi->stageRegisters == expectedRegisters);
        for (int i = 0; i < 6; ++i) {
            CHECK(!decodedDpi->stageMid[static_cast<size_t>(i)]);
            CHECK(decodedDpi->stageOver12k[static_cast<size_t>(i)] == (i == 5));
        }
    }

    settings.dpiStages = {10000, 10100, 12000, 12100, 20100, 22000};
    settings.activeStage = 6;
    if (decodedDpi) {
        const auto special = buildDpiReport(settings, false);
        const auto specialState =
            decodeDpiReport(special.data(), static_cast<int>(special.size()));
        CHECK(specialState.has_value());
        if (specialState) {
            CHECK(specialState->over12kMask == 0x38);
            CHECK(specialState->activeStage == 6);
            for (int i = 0; i < 6; ++i) {
                const int value = settings.dpiStages[static_cast<size_t>(i)];
                CHECK(specialState->stageMid[static_cast<size_t>(i)]
                      == (value >= 10100 && value <= 12000));
                CHECK(specialState->stageOver12k[static_cast<size_t>(i)]
                      == (value > 12000));
            }
        }
    }

    const auto wiredDpi = buildDpiReport(r1::core::DeviceSettings{}, true);
    const auto decodedWiredDpi =
        decodeDpiReport(wiredDpi.data(), static_cast<int>(wiredDpi.size()));
    CHECK(decodedWiredDpi.has_value());
    if (decodedWiredDpi) {
        CHECK(decodedWiredDpi->activeStage == 2);
        CHECK(decodedWiredDpi->over12kMask == 0x20);
        CHECK(decodedWiredDpi->stageRegisters[5] == 0x81);
    }

    auto badDpiChecksum = dpiReport;
    badDpiChecksum[51] = static_cast<uint8_t>(badDpiChecksum[51] ^ 0x01);
    CHECK(!decodeDpiReport(badDpiChecksum.data(), static_cast<int>(badDpiChecksum.size())).has_value());
    auto badDpiMask = dpiReport;
    badDpiMask[7] = 0x00;
    sum = 0;
    for (int i = 3; i <= 49; ++i)
        sum += badDpiMask[static_cast<size_t>(i)];
    badDpiMask[50] = static_cast<uint8_t>((sum >> 8) & 0xff);
    badDpiMask[51] = static_cast<uint8_t>(sum & 0xff);
    CHECK(!decodeDpiReport(badDpiMask.data(), static_cast<int>(badDpiMask.size())).has_value());
    CHECK(!decodeDpiReport(dpiReport.data(), 51).has_value());
}

void testActiveStageValidation()
{
    using namespace r1::hardware::protocol;

    r1::core::DeviceSettings settings;
    for (int stage = r1::core::kMinDpiStage; stage <= r1::core::kMaxDpiStage; ++stage) {
        settings.activeStage = stage;
        auto report = buildDpiReport(settings, false);
        const auto decoded = decodeDpiReport(report.data(), static_cast<int>(report.size()));
        CHECK(decoded.has_value());
        if (decoded)
            CHECK(decoded->activeStage == stage);
    }

    // 0, 7 and 255 are not valid active stages; the decoder must reject the
    // whole report instead of returning a partial snapshot with a bad stage.
    auto baseReport = buildDpiReport(r1::core::DeviceSettings{}, false);
    for (int badStage : {0, 7, 255}) {
        auto report = baseReport;
        report[24] = static_cast<uint8_t>(badStage);
        updateDpiChecksum(report);
        CHECK(!decodeDpiReport(report.data(), static_cast<int>(report.size())).has_value());
    }
}

void testSnapshotDecoding()
{
    using namespace r1::hardware;
    using namespace r1::hardware::protocol;

    auto polling = buildPollingReport(2);
    auto config = buildConfigReport(2, 7, 45, 16, false);
    auto dpi = buildDpiReport(r1::core::DeviceSettings{}, false);

    const auto snapshot = decodeDeviceSnapshot(polling, config, dpi);
    CHECK(snapshot.has_value());
    if (snapshot) {
        CHECK(snapshot->colorModeRepresentable);
        CHECK(snapshot->settings.pollingRate == 2);
        CHECK(snapshot->settings.colorMode == 2);
        CHECK(snapshot->settings.preservedColorModeNibble == -1);
        CHECK(snapshot->settings.sleepMinutes == 7);
        CHECK(snapshot->settings.preservedSleepHalfMinutes == -1);
        CHECK(snapshot->settings.deepSleepMinutes == 45);
        CHECK(snapshot->settings.keyResponseMs == 16);
        CHECK(snapshot->settings.activeStage == 2);
    }

    // Invalid activeStage (0, 7, 255) rejects the entire snapshot: no partial
    // result and no fallback to stage 2.
    for (int badStage : {0, 7, 255}) {
        auto badDpi = buildDpiReport(r1::core::DeviceSettings{}, false);
        // Build the DPI report first so its checksum is valid, then corrupt
        // only byte 24 and recompute the checksum.
        badDpi[24] = static_cast<uint8_t>(badStage);
        updateDpiChecksum(badDpi);
        CHECK(!decodeDpiReport(badDpi.data(), static_cast<int>(badDpi.size()))
                   .has_value());
        CHECK(!decodeDeviceSnapshot(polling, config, badDpi).has_value());
    }

    // Malformed polling tail also rejects the whole snapshot.
    auto badPolling = polling;
    badPolling[8] = 0x01;
    CHECK(!decodeDeviceSnapshot(badPolling, config, dpi).has_value());

    // Malformed config (out-of-range sleep/deep sleep) rejects it too.
    CHECK(!decodeDeviceSnapshot(polling, rawConfigReport(0x00, 0, 5, 8, false), dpi)
               .has_value());
    CHECK(!decodeDeviceSnapshot(polling, rawConfigReport(0x00, 2, 61, 8, false), dpi)
               .has_value());

    // Unrepresentable lighting mode + odd sleep are preserved, not flattened.
    auto staticConfig = rawConfigReport(0x01, 59, 60, 10, false);
    const auto preserved = decodeDeviceSnapshot(polling, staticConfig, dpi);
    CHECK(preserved.has_value());
    if (preserved) {
        CHECK(!preserved->colorModeRepresentable);
        CHECK(preserved->storedColorModeNibble == 0x01);
        CHECK(preserved->settings.colorMode == 0);
        CHECK(preserved->settings.preservedColorModeNibble == 0x01);
        CHECK(preserved->settings.sleepMinutes == 29);
        CHECK(preserved->settings.preservedSleepHalfMinutes == 59);
        CHECK(preserved->settings.deepSleepMinutes == 60);
        const auto applied = buildConfigReport(preserved->settings, false);
        CHECK(applied[3] == 0x10);
        CHECK(applied[8] == 0xFF);
        CHECK(applied[9] == 59);
    }

    // StaticDpi and BreathingDpi are also unrepresentable in the UI.
    for (int nibble : {0x05, 0x06}) {
        const auto raw = decodeDeviceSnapshot(
            polling, rawConfigReport(nibble, 41, 41, 8, false), dpi);
        CHECK(raw.has_value());
        if (raw) {
            CHECK(!raw->colorModeRepresentable);
            CHECK(raw->storedColorModeNibble == nibble);
            CHECK(raw->settings.preservedColorModeNibble == nibble);
            CHECK(raw->settings.preservedSleepHalfMinutes == 41);
            CHECK(raw->settings.deepSleepMinutes == 41);
        }
    }
}

// Regression against the real Report 0x05 captures recorded in
// docs/HARDWARE-VALIDATION.md. In particular the Static capture has bytes 6/8
// as `ff 00`, while the old from-settings builder produced `00 ff`; the raw
// snapshot path must preserve those bytes and every other non-patched field.
void testDocumentedConfigReportCaptures()
{
    using namespace r1::hardware::protocol;

    struct Capture {
        std::vector<uint8_t> bytes;
        int nibble;
        int sleepHalfMinutes;
        int deepSleepMinutes;
        int keyResponseMs;
    };

    const std::vector<Capture> captures = {
        {{0x05, 0x0f, 0x01, 0x20, 0x21, 0x38, 0x00, 0x00, 0xff, 0x04,
          0x06, 0x01, 0x82, 0x00, 0x00},
         0x02, 4, 35, 12},
        {{0x05, 0x0f, 0x01, 0x40, 0x21, 0x88, 0x00, 0x00, 0xff, 0x3c,
          0x19, 0x02, 0x3d, 0x00, 0x00},
         0x04, 60, 40, 50},
        {{0x05, 0x0f, 0x01, 0x30, 0x01, 0x58, 0x00, 0x00, 0xff, 0x02,
          0x05, 0x01, 0x8f, 0x00, 0x00},
         0x03, 2, 5, 10},
        {{0x05, 0x0f, 0x01, 0x00, 0x01, 0x58, 0x00, 0x00, 0x00, 0x02,
          0x05, 0x00, 0x60, 0x00, 0x00},
         0x00, 2, 5, 10},
        {{0x05, 0x0f, 0x01, 0x10, 0x01, 0x58, 0xff, 0x00, 0x00, 0x02,
          0x05, 0x01, 0x6f, 0x00, 0x00},
         0x01, 2, 5, 10},
        {{0x05, 0x0f, 0x01, 0x20, 0x11, 0x98, 0x00, 0x00, 0xff, 0x0e,
          0x09, 0x01, 0xdf},
         0x02, 14, 25, 18},
        {{0x05, 0x0f, 0x01, 0x30, 0x01, 0xc8, 0x00, 0x00, 0xff, 0x06,
          0x03, 0x02, 0x01, 0x00, 0x00},
         0x03, 6, 12, 6},
    };

    for (const Capture &capture : captures) {
        const auto decoded = decodeConfigReport(
            capture.bytes.data(), static_cast<int>(capture.bytes.size()));
        CHECK(decoded.has_value());
        if (!decoded)
            continue;
        CHECK(decoded->colorModeNibble == capture.nibble);
        CHECK(decoded->sleepHalfMinutes == capture.sleepHalfMinutes);
        CHECK(decoded->deepSleepMinutes == capture.deepSleepMinutes);
        CHECK(decoded->keyResponseMs == capture.keyResponseMs);

        r1::core::DeviceSettings settings;
        if (capture.nibble == 0x00) {
            settings.colorMode = 0;
        } else if (capture.nibble == 0x02) {
            settings.colorMode = 1;
        } else if (capture.nibble == 0x03) {
            settings.colorMode = 2;
        } else if (capture.nibble == 0x04) {
            settings.colorMode = 3;
        } else {
            settings.colorMode = 0;
            settings.preservedColorModeNibble = capture.nibble;
        }
        settings.sleepMinutes = capture.sleepHalfMinutes / 2;
        if (capture.sleepHalfMinutes % 2 != 0)
            settings.preservedSleepHalfMinutes = capture.sleepHalfMinutes;
        settings.deepSleepMinutes = capture.deepSleepMinutes;
        settings.keyResponseMs = capture.keyResponseMs;
        // Unrelated fields must not alter the configuration report.
        settings.pollingRate = 3;
        settings.dpiStages = {400, 800, 1600, 2400, 3200, 6000};
        settings.activeStage = 6;

        const auto patched = buildConfigReportFromRaw(capture.bytes, settings, false);
        CHECK(patched == capture.bytes);
    }

    // The Static capture's bytes 6/8 are the ones the from-settings builder
    // reconstructed differently. The raw path must keep `ff 00`.
    const std::vector<uint8_t> staticCapture = {
        0x05, 0x0f, 0x01, 0x10, 0x01, 0x58, 0xff, 0x00,
        0x00, 0x02, 0x05, 0x01, 0x6f, 0x00, 0x00};
    CHECK(staticCapture[6] == 0xff);
    CHECK(staticCapture[8] == 0x00);
    CHECK(buildConfigReport(1, 1, 5, 10, false)[6] == 0x00);
    CHECK(buildConfigReport(1, 1, 5, 10, false)[8] == 0xff);

    r1::core::DeviceSettings changed;
    changed.colorMode = 0;
    changed.preservedColorModeNibble = 0x01;
    changed.sleepMinutes = 7;
    changed.deepSleepMinutes = 35;
    changed.keyResponseMs = 12;
    const auto modified = buildConfigReportFromRaw(staticCapture, changed, false);
    CHECK(modified.size() == 15u);
    CHECK(modified[3] == 0x10); // lighting nibble preserved
    CHECK(modified[4] == 0x21); // deep sleep 35 high
    CHECK(modified[5] == 0x38); // deep sleep 35 low
    CHECK(modified[6] == 0xff); // unknown byte preserved
    CHECK(modified[7] == 0x00); // unknown byte preserved
    CHECK(modified[8] == 0x00); // unknown byte preserved
    CHECK(modified[9] == 14);   // 7 minutes
    CHECK(modified[10] == 6);   // 12 ms
    CHECK(modified[13] == 0x00);
    CHECK(modified[14] == 0x00);
    const auto modifiedState =
        decodeConfigReport(modified.data(), static_cast<int>(modified.size()));
    CHECK(modifiedState.has_value());
    if (modifiedState) {
        CHECK(modifiedState->colorModeNibble == 0x01);
        CHECK(modifiedState->sleepHalfMinutes == 14);
        CHECK(modifiedState->deepSleepMinutes == 35);
        CHECK(modifiedState->keyResponseMs == 12);
    }

    // A snapshot with non-zero unknown bytes and trailing bytes keeps all of
    // them verbatim; only known fields and the checksum are touched.
    auto synthetic = staticCapture;
    synthetic[6] = 0x5a;
    synthetic[7] = 0xa5;
    synthetic[8] = 0x3c;
    synthetic[13] = 0x42;
    synthetic[14] = 0x24;
    updateConfigChecksum(synthetic);
    const auto preservedUnknown =
        buildConfigReportFromRaw(synthetic, changed, false);
    CHECK(preservedUnknown.size() == synthetic.size());
    CHECK(preservedUnknown[6] == 0x5a);
    CHECK(preservedUnknown[7] == 0xa5);
    CHECK(preservedUnknown[8] == 0x3c);
    CHECK(preservedUnknown[13] == 0x42);
    CHECK(preservedUnknown[14] == 0x24);
    CHECK(decodeConfigReport(preservedUnknown.data(),
                             static_cast<int>(preservedUnknown.size()))
              .has_value());

    // Invalid snapshots are refused instead of being patched/sent.
    CHECK(buildConfigReportFromRaw({}, changed, false).empty());
    CHECK(buildConfigReportFromRaw(
              std::vector<uint8_t>(staticCapture.begin(), staticCapture.begin() + 12),
              changed, false).empty());
    CHECK(buildConfigReportFromRaw(staticCapture, changed, true).empty());
    auto badChecksum = staticCapture;
    badChecksum[12] = static_cast<uint8_t>(badChecksum[12] ^ 0x01);
    CHECK(buildConfigReportFromRaw(badChecksum, changed, false).empty());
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

    const r1::hardware::ReadResult read =
        r1::hardware::readSettings(QStringLiteral("/nonexistent/r1"));
    CHECK(!read.ok());
    CHECK(!read.snapshot.has_value());
    CHECK(read.status == r1::hardware::ReadStatus::DeviceResolutionFailed);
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
        ApplyResult::DeviceRejected,
        ApplyResult::AcknowledgmentTimeout,
        ApplyResult::ReadbackFailed,
        ApplyResult::VerificationFailed,
        ApplyResult::RolledBack,
        ApplyResult::RollbackFailed,
        ApplyResult::UnsupportedDevice,
    };
    for (ApplyResult result : results) {
        const QString text = r1::hardware::describeApplyResult(result);
        CHECK(!text.isEmpty());
        CHECK(text != QStringLiteral("Unknown error"));
    }

    // The busy message has to tell the user what to do, not just that it failed.
    const QString busy = r1::hardware::describeApplyResult(ApplyResult::DeviceBusy);
    CHECK(busy.contains(QStringLiteral("another"), Qt::CaseInsensitive));

    // A failed apply that was undone has to say the device is unchanged, so
    // the user does not assume a partial update is still in place; the
    // opposite case must not claim that.
    const QString rolledBack = r1::hardware::describeApplyResult(ApplyResult::RolledBack);
    const QString rollbackFailed =
        r1::hardware::describeApplyResult(ApplyResult::RollbackFailed);
    CHECK(rolledBack.contains(QStringLiteral("restored"), Qt::CaseInsensitive));
    CHECK(rolledBack.contains(QStringLiteral("unchanged"), Qt::CaseInsensitive));
    CHECK(rollbackFailed.contains(QStringLiteral("could not be restored"),
                                  Qt::CaseInsensitive));
    CHECK(rolledBack != rollbackFailed);
}

} // namespace

int main()
{
    testPollingReports();
    testConfigReport();
    testPreservedRawConfigValues();
    testDpiCodec();
    testDpiGridSnapping();
    testDpiReport();
    testSyncPreamble();
    testWriteAckDecoding();
    testQueryHandshake();
    testReadbackDecoders();
    testActiveStageValidation();
    testSnapshotDecoding();
    testDocumentedConfigReportCaptures();
    testBatteryFrames();
    testControllerErrorPaths();
    testApplyResultDescriptions();

    if (failures == 0)
        std::printf("ALL PROTOCOL TESTS PASSED\n");
    else
        std::printf("PROTOCOL TESTS FAILED: %d\n", failures);
    return failures == 0 ? 0 : 1;
}