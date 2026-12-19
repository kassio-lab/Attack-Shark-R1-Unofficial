#include "hardware/protocol.h"

#include <algorithm>
#include <array>

namespace r1::hardware::protocol {

namespace {

constexpr std::array<std::array<uint8_t, 2>, 4> kPollingPatterns{{
    {{0x08, 0xF7}}, // 125 Hz
    {{0x04, 0xFB}}, // 250 Hz
    {{0x02, 0xFD}}, // 500 Hz
    {{0x01, 0xFE}}, // 1000 Hz
}};

constexpr std::array<uint8_t, 4> kColorModeOpcodes{{0x00, 0x20, 0x30, 0x40}};

constexpr std::array<uint8_t, 25> kDpiFixedBlock{{
    0xff, 0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0xff, 0xff,
    0xff, 0x00, 0x00, 0xff, 0xff, 0xff, 0x00, 0xff, 0xff, 0x40,
    0x00, 0xff, 0xff, 0xff, 0x02
}};

uint8_t baseDpiCode(int index)
{
    if (index < 0)
        index = 0;
    if (index > 199)
        index = 199;

    int skipped = 0;
    if (index < 17) {
        skipped = index < 6 ? 0 : (index < 11 ? 1 : 2);
    } else {
        const int offset = index - 17;
        skipped = 2 + 3 * (offset / 17);
        const int remainder = offset % 17;
        skipped += (remainder >= 0 ? 1 : 0)
                 + (remainder >= 5 ? 1 : 0)
                 + (remainder >= 11 ? 1 : 0);
    }
    return static_cast<uint8_t>(1 + index + skipped);
}

} // namespace

bool isWiredProduct(uint16_t productId)
{
    return productId == kPidWired || productId == kPidWiredLegacy;
}

std::vector<uint8_t> buildPollingReport(int pollingRateIndex)
{
    const int index = std::clamp(pollingRateIndex, 0, 3);
    const auto &pattern = kPollingPatterns[static_cast<size_t>(index)];
    return {0x06, 0x09, 0x01, pattern[0], pattern[1], 0x00, 0x00, 0x00, 0x00};
}

std::vector<uint8_t> buildConfigReport(int colorMode, int sleepMinutes,
                                       int deepSleepMinutes, int keyResponseMs,
                                       bool wired)
{
    const int mode = std::clamp(colorMode, 0, 3);
    std::vector<uint8_t> report(wired ? 13 : 15, 0x00);
    report[0] = 0x05;
    report[1] = wired ? 0x0D : 0x0F;
    report[2] = 0x01;
    report[3] = kColorModeOpcodes[static_cast<size_t>(mode)];
    report[4] = static_cast<uint8_t>((deepSleepMinutes & 0xF0) | 1);
    report[5] = static_cast<uint8_t>(((deepSleepMinutes & 0x0F) << 4) | 8);
    report[8] = mode == 0 ? 0x00 : 0xFF;
    report[9] = static_cast<uint8_t>(sleepMinutes * 2);
    report[10] = static_cast<uint8_t>(keyResponseMs / 2);

    int sum = 0;
    for (int i = 3; i <= 10; ++i)
        sum += report[i];
    const uint16_t checksum = static_cast<uint16_t>(sum & 0xffff);
    report[11] = static_cast<uint8_t>((checksum >> 8) & 0xff);
    report[12] = static_cast<uint8_t>(checksum & 0xff);
    return report;
}

uint8_t encodeDpi(int dpi)
{
    if (dpi > core::kMaxDpi)
        return 0x00;
    if (dpi <= 50)
        return baseDpiCode(0);

    if (dpi <= 10000) {
        const int index = std::clamp((dpi - 51) / 50 + 1, 0, 199);
        return baseDpiCode(index);
    }

    if (dpi <= 20100) {
        if (dpi <= 20000) {
            const int index = dpi <= 10100 ? 100
                                           : 100 + std::clamp((dpi - 10101) / 100 + 1, 0, 99);
            return baseDpiCode(index);
        }
        return baseDpiCode(199);
    }

    const int slot = std::clamp((dpi - 20101) / 100 + 1, 1, 19);
    return baseDpiCode(100 + (slot - 1) / 2);
}

std::vector<uint8_t> buildDpiReport(const core::DeviceSettings &settings, bool wired)
{
    std::vector<uint8_t> report(wired ? 52 : 56, 0x00);
    report[0] = 0x04;
    report[1] = wired ? 0x34 : 0x38;
    report[2] = 0x01;
    report[3] = settings.angleSnap ? 0x01 : 0x00;
    report[4] = settings.rippleControl ? 0x01 : 0x00;
    report[5] = 0x3f;

    uint8_t highDpiMask = 0;
    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i) {
        if (settings.dpiStages[i] > 12000)
            highDpiMask |= static_cast<uint8_t>(1u << i);
    }
    report[6] = highDpiMask;
    report[7] = highDpiMask;

    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i) {
        report[8 + i] = encodeDpi(settings.dpiStages[i]);
        const int dpi = settings.dpiStages[i];
        report[16 + i] = (dpi >= 10100 && dpi <= 12000) ? 0x01 : 0x00;
    }

    report[24] = static_cast<uint8_t>(settings.activeStage);
    std::copy(kDpiFixedBlock.begin(), kDpiFixedBlock.end(), report.begin() + 25);

    int sum = 0;
    for (int i = 3; i <= 49; ++i)
        sum += report[i];
    const uint16_t checksum = static_cast<uint16_t>(sum & 0xffff);
    report[50] = static_cast<uint8_t>((checksum >> 8) & 0xff);
    report[51] = static_cast<uint8_t>(checksum & 0xff);
    return report;
}

std::optional<BatteryReading> decodeBatteryFrame(const uint8_t *bytes, int length)
{
    if (!bytes || length < kBatteryMinPacketLength || bytes[0] != 0x03)
        return std::nullopt;

    const uint8_t tag = bytes[1];
    const uint8_t kind = bytes[2];

    if (tag == 0x55 && kind == 0x40 && bytes[3] == 0x01) {
        const int percent = bytes[4];
        if (percent > 100)
            return std::nullopt;
        BatteryReading reading;
        reading.available = true;
        reading.charging = false;
        reading.percent = percent;
        return reading;
    }

    if (tag == 0x10 && kind == 0x40) {
        const uint8_t state = bytes[3];
        const int level = bytes[4];
        if (level > 10)
            return std::nullopt;
        BatteryReading reading;
        reading.available = true;
        reading.percent = level * 10;
        if (state == 0x02) {
            reading.percent = 100;
            reading.charging = false;
        } else if (state == 0x03) {
            reading.charging = true;
        } else {
            reading.charging = false;
        }
        return reading;
    }

    if (tag == 0x10 && kind == 0x60) {
        const int level = bytes[3];
        if (level < 1 || level > 10)
            return std::nullopt;
        BatteryReading reading;
        reading.available = true;
        reading.charging = false;
        reading.percent = level * 10;
        return reading;
    }

    return std::nullopt;
}

} // namespace r1::hardware::protocol
