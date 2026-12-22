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

// UI color mode index -> firmware lighting mode nibble. The R1 firmware also
// understands 0x1 (Static), 0x5 (StaticDpi) and 0x6 (BreathingDpi); the UI only
// exposes four entries and those three are decoded as "no UI equivalent".
constexpr std::array<uint8_t, 4> kColorModeNibbles{{0x00, 0x02, 0x03, 0x04}};

constexpr uint8_t kMaxFirmwareLightMode = 0x06;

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

uint8_t colorModeNibble(int colorMode)
{
    const int mode = std::clamp(colorMode, 0, 3);
    return kColorModeNibbles[static_cast<size_t>(mode)];
}

namespace {

std::vector<uint8_t> buildConfigReportRaw(int colorModeNibbleValue,
                                          int sleepHalfMinutes,
                                          int deepSleepMinutes, int keyResponseMs,
                                          bool wired)
{
    std::vector<uint8_t> report(wired ? 13 : 15, 0x00);
    report[0] = 0x05;
    report[1] = wired ? 0x0D : 0x0F;
    report[2] = 0x01;
    report[3] = static_cast<uint8_t>((colorModeNibbleValue & 0x0F) << 4);
    report[4] = static_cast<uint8_t>((deepSleepMinutes & 0xF0) | 1);
    report[5] = static_cast<uint8_t>(((deepSleepMinutes & 0x0F) << 4) | 8);
    report[8] = colorModeNibbleValue == 0 ? 0x00 : 0xFF;
    report[9] = static_cast<uint8_t>(sleepHalfMinutes);
    report[10] = static_cast<uint8_t>(keyResponseMs / 2);

    int sum = 0;
    for (int i = 3; i <= 10; ++i)
        sum += report[i];
    const uint16_t checksum = static_cast<uint16_t>(sum & 0xffff);
    report[11] = static_cast<uint8_t>((checksum >> 8) & 0xff);
    report[12] = static_cast<uint8_t>(checksum & 0xff);
    return report;
}

} // namespace

std::vector<uint8_t> buildConfigReport(int colorMode, int sleepMinutes,
                                       int deepSleepMinutes, int keyResponseMs,
                                       bool wired)
{
    const int mode = std::clamp(colorMode, 0, 3);
    return buildConfigReportRaw(colorModeNibble(mode), sleepMinutes * 2,
                                deepSleepMinutes, keyResponseMs, wired);
}

int effectiveColorModeNibble(const core::DeviceSettings &settings)
{
    if (settings.preservedColorModeNibble >= 0)
        return settings.preservedColorModeNibble;
    return colorModeNibble(settings.colorMode);
}

int effectiveSleepHalfMinutes(const core::DeviceSettings &settings)
{
    if (settings.preservedSleepHalfMinutes > 0)
        return settings.preservedSleepHalfMinutes;
    return settings.sleepMinutes * 2;
}

std::vector<uint8_t> buildConfigReport(const core::DeviceSettings &settings,
                                       bool wired)
{
    return buildConfigReportRaw(effectiveColorModeNibble(settings),
                                effectiveSleepHalfMinutes(settings),
                                settings.deepSleepMinutes,
                                settings.keyResponseMs, wired);
}

uint8_t encodeDpi(int dpi)
{
    if (dpi > core::kMaxDpi)
        return 0x00;

    // Only the 320 values of the sensor step grid are representable. Snapping
    // first keeps encodeDpi(dpi) == encodeDpi(snapDpiToSupportedGrid(dpi)) for
    // every input, so the UI never shows a value the mouse was not sent.
    const int snapped = core::snapDpiToSupportedGrid(dpi);
    if (snapped <= 50)
        return baseDpiCode(0);

    if (snapped <= 10000) {
        const int index = std::clamp((snapped - 51) / 50 + 1, 0, 199);
        return baseDpiCode(index);
    }

    if (snapped <= 20100) {
        if (snapped <= 20000) {
            const int index = snapped <= 10100
                                   ? 100
                                   : 100 + std::clamp((snapped - 10101) / 100 + 1, 0, 99);
            return baseDpiCode(index);
        }
        return baseDpiCode(199);
    }

    const int slot = std::clamp((snapped - 20101) / 100 + 1, 1, 19);
    return baseDpiCode(100 + (slot - 1) / 2);
}

int decodeDpi(uint8_t registerByte, bool stageMid, bool stageOver12k)
{
    if (registerByte == 0)
        return 0;

    // Walk the 320 grid points in ascending order. The stage flags distinguish
    // 10000 from 20000/20100, which share register 0xeb, and the lowest value
    // sharing a register wins among the ambiguous pairs.
    for (int dpi = core::kMinDpi; dpi <= core::kMaxLowResolutionDpi;
         dpi += core::kLowResolutionDpiStep) {
        if (encodeDpi(dpi) == registerByte && !stageMid && !stageOver12k)
            return dpi;
    }
    for (int dpi = core::kMaxLowResolutionDpi + core::kHighResolutionDpiStep;
         dpi <= core::kMaxDpi; dpi += core::kHighResolutionDpiStep) {
        if (encodeDpi(dpi) != registerByte)
            continue;
        const bool mid = dpi >= 10100 && dpi <= 12000;
        const bool over = dpi > 12000;
        if (mid == stageMid && over == stageOver12k)
            return dpi;
    }
    return 0;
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
        if (core::snapDpiToSupportedGrid(settings.dpiStages[i]) > 12000)
            highDpiMask |= static_cast<uint8_t>(1u << i);
    }
    report[6] = highDpiMask;
    report[7] = highDpiMask;

    for (int i = 0; i < core::DeviceSettings::kDpiStageCount; ++i) {
        const int dpi = core::snapDpiToSupportedGrid(settings.dpiStages[i]);
        report[8 + i] = encodeDpi(dpi);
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

namespace {

bool verifyBe16Checksum(const uint8_t *bytes, int length, int first, int last,
                        int checksumOffset)
{
    if (!bytes || first < 0 || last < first || last >= length
        || checksumOffset < 0 || checksumOffset + 1 >= length) {
        return false;
    }
    int sum = 0;
    for (int i = first; i <= last; ++i)
        sum += bytes[i];
    sum &= 0xffff;
    return bytes[checksumOffset] == ((sum >> 8) & 0xff)
        && bytes[checksumOffset + 1] == (sum & 0xff);
}

} // namespace

std::vector<uint8_t> buildSyncPreambleReport(bool wired)
{
    std::vector<uint8_t> report(wired ? 6u : 10u, 0x00);
    report[0] = 0x0C;
    report[1] = 0x0A;
    report[2] = 0x01;
    report[3] = 0xFE;
    report[4] = 0x01;
    report[5] = 0xFE;
    return report;
}

std::optional<int> decodePollingReport(const uint8_t *bytes, int length)
{
    // Report 0x06 is 9 bytes; the trailing four bytes are fixed zero in every
    // hardware read-back (06 09 01 <pattern> <complement> 00 00 00 00).
    if (!bytes || length < 9 || bytes[0] != 0x06 || bytes[1] != 0x09
        || bytes[2] != 0x01) {
        return std::nullopt;
    }
    for (int i = 5; i < 9; ++i) {
        if (bytes[i] != 0x00)
            return std::nullopt;
    }

    int index = -1;
    switch (bytes[3]) {
    case 0x08:
        index = 0;
        break;
    case 0x04:
        index = 1;
        break;
    case 0x02:
        index = 2;
        break;
    case 0x01:
        index = 3;
        break;
    default:
        return std::nullopt;
    }
    if (bytes[4] != static_cast<uint8_t>(~bytes[3]))
        return std::nullopt;
    return index;
}

std::optional<ConfigReportState> decodeConfigReport(const uint8_t *bytes, int length)
{
    if (!bytes || length < 13 || bytes[0] != 0x05)
        return std::nullopt;
    if (bytes[1] != 0x0F && bytes[1] != 0x0D)
        return std::nullopt;
    if (!verifyBe16Checksum(bytes, length, 3, 10, 11))
        return std::nullopt;

    ConfigReportState state;
    const int nibble = (bytes[3] >> 4) & 0x0F;
    if (nibble > kMaxFirmwareLightMode)
        return std::nullopt;
    state.colorModeNibble = nibble;
    switch (nibble) {
    case 0x00:
        state.colorMode = 0;
        break;
    case 0x02:
        state.colorMode = 1;
        break;
    case 0x03:
        state.colorMode = 2;
        break;
    case 0x04:
        state.colorMode = 3;
        break;
    default:
        // Static (0x1), StaticDpi (0x5) and BreathingDpi (0x6) are valid
        // firmware modes with no entry in this UI.
        state.colorMode = -1;
        break;
    }

    state.deepSleepMinutes = (bytes[4] & 0xF0) | (bytes[5] >> 4);
    state.sleepHalfMinutes = bytes[9];
    const int debounceSteps = bytes[10];
    if (state.deepSleepMinutes < 1 || state.deepSleepMinutes > 60
        || state.sleepHalfMinutes < 1 || state.sleepHalfMinutes > 60
        || debounceSteps < 2 || debounceSteps > 25) {
        return std::nullopt;
    }
    state.keyResponseMs = debounceSteps * 2;
    return state;
}

std::vector<uint8_t> buildConfigReportFromRaw(
    const std::vector<uint8_t> &rawSnapshot,
    const core::DeviceSettings &settings, bool wired)
{
    if (rawSnapshot.size() < 13)
        return {};
    if (rawSnapshot[1] != (wired ? 0x0D : 0x0F))
        return {};
    if (!decodeConfigReport(rawSnapshot.data(),
                            static_cast<int>(rawSnapshot.size()))) {
        return {};
    }

    std::vector<uint8_t> report = rawSnapshot;
    const int nibble = effectiveColorModeNibble(settings) & 0x0F;
    // Byte 3 high nibble is the lighting mode; keep its low nibble.
    report[3] = static_cast<uint8_t>((report[3] & 0x0F) | (nibble << 4));
    const int deepSleep = settings.deepSleepMinutes;
    // Deep sleep is split across bytes 4..5; preserve the other nibbles.
    report[4] = static_cast<uint8_t>((report[4] & 0x0F) | (deepSleep & 0xF0));
    report[5] = static_cast<uint8_t>((report[5] & 0x0F)
                                     | ((deepSleep & 0x0F) << 4));
    report[9] = static_cast<uint8_t>(effectiveSleepHalfMinutes(settings));
    report[10] = static_cast<uint8_t>(settings.keyResponseMs / 2);

    int sum = 0;
    for (int i = 3; i <= 10; ++i)
        sum += report[i];
    const uint16_t checksum = static_cast<uint16_t>(sum & 0xffff);
    report[11] = static_cast<uint8_t>((checksum >> 8) & 0xff);
    report[12] = static_cast<uint8_t>(checksum & 0xff);
    return report;
}

std::optional<DpiReportState> decodeDpiReport(const uint8_t *bytes, int length)
{
    if (!bytes || length < 52 || bytes[0] != 0x04)
        return std::nullopt;
    if (bytes[1] != 0x38 && bytes[1] != 0x34)
        return std::nullopt;
    if (!verifyBe16Checksum(bytes, length, 3, 49, 50))
        return std::nullopt;
    if (bytes[6] != bytes[7])
        return std::nullopt;

    DpiReportState state;
    state.angleSnap = bytes[3] != 0;
    state.rippleControl = bytes[4] != 0;
    state.enabledMask = bytes[5];
    state.over12kMask = bytes[6];
    for (int i = 0; i < 6; ++i) {
        state.stageRegisters[static_cast<size_t>(i)] = bytes[8 + i];
        state.stageMid[static_cast<size_t>(i)] = bytes[16 + i] != 0;
        state.stageOver12k[static_cast<size_t>(i)] =
            (state.over12kMask & (1u << i)) != 0;
    }
    if (bytes[24] < core::kMinDpiStage || bytes[24] > core::kMaxDpiStage)
        return std::nullopt;
    state.activeStage = bytes[24];
    return state;
}

std::optional<WriteAck> decodeWriteAckFrame(const uint8_t *bytes, int length)
{
    if (!bytes || length < 5 || bytes[0] != 0x03 || bytes[2] != 0x50)
        return std::nullopt;
    if (bytes[1] != 0x10 && bytes[1] != 0x55)
        return std::nullopt;

    WriteAck ack;
    ack.reportId = bytes[4];
    ack.success = bytes[3] == 0x00;
    return ack;
}

std::array<uint8_t, 8> buildQueryPrepReport(uint8_t targetReportId,
                                            uint8_t targetLength,
                                            uint8_t argument)
{
    return {0xA0, targetReportId, targetLength, 0x00, argument, 0x00, 0x00, 0x00};
}

bool parseQueryReady(const uint8_t *bytes, int length)
{
    return bytes && length >= 2 && bytes[0] == 0xA0 && bytes[1] == 0x01;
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
