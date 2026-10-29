// The platform's mappers: ESP-IDF's codes into the core's values. Built on the
// host against the copies in firmware/host/espshim.
#include "platform/NvsReadMapper.h"
#include "platform/ResetReasonMapper.h"
#include "platform/WaitTicksMapper.h"
#include "platform/WakeReasonMapper.h"
#include "esp_sleep.h"
#include "nvs.h"
#include <gtest/gtest.h>
#include <array>
#include <utility>

using namespace ubisum;

// --- Reset reason ----------------------------------------------------------

// Every value of esp_reset_reason_t, each with its reason.
TEST(ResetReasonMapper, EveryValueOfTheChip) {
    const std::array<std::pair<esp_reset_reason_t, ResetReason>, 16> table{{
        {ESP_RST_UNKNOWN, ResetReason::Other},
        {ESP_RST_POWERON, ResetReason::PowerOn},
        {ESP_RST_EXT, ResetReason::Other},
        {ESP_RST_SW, ResetReason::Software},
        {ESP_RST_PANIC, ResetReason::Panic},
        {ESP_RST_INT_WDT, ResetReason::Watchdog},
        {ESP_RST_TASK_WDT, ResetReason::Watchdog},
        {ESP_RST_WDT, ResetReason::Watchdog},
        {ESP_RST_DEEPSLEEP, ResetReason::DeepSleepWake},
        {ESP_RST_BROWNOUT, ResetReason::Brownout},
        {ESP_RST_SDIO, ResetReason::Other},
        {ESP_RST_USB, ResetReason::Other},
        {ESP_RST_JTAG, ResetReason::Other},
        {ESP_RST_EFUSE, ResetReason::Other},
        {ESP_RST_PWR_GLITCH, ResetReason::Brownout},
        {ESP_RST_CPU_LOCKUP, ResetReason::Panic},
    }};
    for (const auto& [chip, expected] : table)
    {
        EXPECT_EQ(ResetReasonMapper::fromChip(chip), expected) << "esp_reset_reason_t " << int(chip);
    }
}

// A number outside the enum is not a fault and not a power-on.
TEST(ResetReasonMapper, UnknownNumberIsOther) {
    EXPECT_EQ(ResetReasonMapper::fromChip(static_cast<esp_reset_reason_t>(99)), ResetReason::Other);
}

// --- Wake reasons ----------------------------------------------------------

namespace {

constexpr uint32_t bit(esp_sleep_source_t cause) {
    return 1u << static_cast<uint32_t>(cause);
}
constexpr uint32_t reason(WakeReason r) {
    return static_cast<uint32_t>(r);
}

constexpr std::array<WakePin, 3> kPins{{
    {4, WakeReason::Motion},
    {5, WakeReason::TamperA},
    {40, WakeReason::Pmu},
}};

}  // namespace

TEST(WakeReasonMapper, NotAWakeGivesNothing) {
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_UNDEFINED), 0, kPins), 0u);
    EXPECT_EQ(WakeReasonMapper::fromChip(0, 0, kPins), 0u);
}

TEST(WakeReasonMapper, Timer) {
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_TIMER), 0, kPins), reason(WakeReason::Timer));
}

// The pins count only when ext1 is a cause; each pin gives its own reason.
TEST(WakeReasonMapper, Ext1PinsByTheTable) {
    const uint64_t pins = (1ull << 4) | (1ull << 40);
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_EXT1), pins, kPins),
              reason(WakeReason::Motion) | reason(WakeReason::Pmu));
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_TIMER), pins, kPins), reason(WakeReason::Timer));
}

TEST(WakeReasonMapper, TimerAndExt1Together) {
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_TIMER) | bit(ESP_SLEEP_WAKEUP_EXT1), 1ull << 5, kPins),
              reason(WakeReason::Timer) | reason(WakeReason::TamperA));
}

// A pin not in the table, and causes the device never sets up, are not reported.
TEST(WakeReasonMapper, UnknownPinsAndCausesAreLeftOut) {
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_EXT1), 1ull << 9, kPins), 0u);
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_EXT0) | bit(ESP_SLEEP_WAKEUP_ULP), 0, kPins), 0u);
    EXPECT_EQ(WakeReasonMapper::fromChip(bit(ESP_SLEEP_WAKEUP_EXT1), 1ull << 4, {}), 0u);
}

// --- NVS read --------------------------------------------------------------

TEST(NvsReadMapper, RecordOfTheExpectedLengthIsFound) {
    EXPECT_EQ(NvsReadMapper::fromRead(ESP_OK, 14, 14), CrashCounterLoad::Outcome::Found);
}

// An older layout under the key is not a broken store.
TEST(NvsReadMapper, OtherLayoutIsAbsent) {
    EXPECT_EQ(NvsReadMapper::fromRead(ESP_OK, 10, 14), CrashCounterLoad::Outcome::Absent);
    EXPECT_EQ(NvsReadMapper::fromRead(ESP_ERR_NVS_INVALID_LENGTH, 14, 14), CrashCounterLoad::Outcome::Absent);
    EXPECT_EQ(NvsReadMapper::fromRead(ESP_ERR_NVS_TYPE_MISMATCH, 0, 14), CrashCounterLoad::Outcome::Absent);
}

// A clean chip, or a damaged record NVS dropped.
TEST(NvsReadMapper, NotFoundIsAbsent) {
    EXPECT_EQ(NvsReadMapper::fromRead(ESP_ERR_NVS_NOT_FOUND, 0, 14), CrashCounterLoad::Outcome::Absent);
}

TEST(NvsReadMapper, OtherCodesFail) {
    for (esp_err_t code : {ESP_FAIL, ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_NOT_INITIALIZED, 0x105})
    {
        EXPECT_EQ(NvsReadMapper::fromRead(code, 14, 14), CrashCounterLoad::Outcome::Failed) << code;
    }
}

// --- Wait ticks ------------------------------------------------------------

namespace {
constexpr uint32_t kTickUs = 10'000;
constexpr uint32_t kForever = 0xFFFF'FFFFu;
constexpr uint64_t kNow = 5'000'000'000ULL;
}  // namespace

TEST(WaitTicksMapper, NoMomentWaitsForEver) {
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, std::nullopt, kTickUs, kForever), kForever);
}

// A moment now or in the past: one tick, and no unsigned wrap.
TEST(WaitTicksMapper, MomentNotLaterThanNowIsOneTick) {
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow, kTickUs, kForever), 1u);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow - 1, kTickUs, kForever), 1u);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, 0, kTickUs, kForever), 1u);
}

// Rounded up: never shorter than asked.
TEST(WaitTicksMapper, RoundsUpToWholeTicks) {
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow + 1, kTickUs, kForever), 1u);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow + kTickUs, kTickUs, kForever), 1u);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow + kTickUs + 1, kTickUs, kForever), 2u);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow + 60 * 1'000'000ULL, kTickUs, kForever), 6000u);
}

// A finite wait never becomes "for ever".
TEST(WaitTicksMapper, LongWaitStopsShortOfForever) {
    const uint64_t far = kNow + static_cast<uint64_t>(kForever) * kTickUs + 5;
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, far, kTickUs, kForever), kForever - 1);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, UINT64_MAX, kTickUs, kForever), kForever - 1);
    EXPECT_EQ(WaitTicksMapper::ticks(kNow, kNow + 3 * kTickUs, kTickUs, 3), 2u);
}
