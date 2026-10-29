#include "platform/EspDeepSleep.h"
#include "esp_sleep.h"
#include <cstdio>

namespace ubisum {

namespace {

constexpr const char* kTag = "sleep";

const char* planName(SleepReason r)
{
    switch (r) {
        case SleepReason::Regular:
            return "regular";
        case SleepReason::Forced:
            return "forced";
        case SleepReason::SafeMode:
            return "safe mode";
    }
    return "?";
}

} // namespace

bool EspDeepSleep::tryDeepSleep(const SleepPlan& plan)
{
    if (plan.reason() == SleepReason::Regular && !check_.closeAndCheck(plan))
        return false;

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    const std::optional<uint64_t> wakeAtUs = plan.wakeAtUs();
    if (wakeAtUs)
    {
        const uint64_t nowUs = clock_.nowMonotonicUs();
        uint64_t sleepUs = kShortestSleepUs;
        if (*wakeAtUs > nowUs + kShortestSleepUs)
        {
            sleepUs = *wakeAtUs - nowUs;
        }
        esp_sleep_enable_timer_wakeup(sleepUs);
        log_.info(kTag, "%s, timer in %llu ms; not set up: motion %d, tamper 0x%02x, pmu %d", planName(plan.reason()),
                  static_cast<unsigned long long>(sleepUs / 1000), plan.motion() ? 1 : 0,
                  static_cast<unsigned>(plan.tamperMask()), plan.pmu() ? 1 : 0);
    }
    else
    {
        log_.warn(kTag, "%s, NO WAKE SOURCE: only a reset wakes the chip; not set up: motion %d, tamper 0x%02x, pmu %d",
                  planName(plan.reason()), plan.motion() ? 1 : 0, static_cast<unsigned>(plan.tamperMask()),
                  plan.pmu() ? 1 : 0);
    }
    fflush(stdout);
    esp_deep_sleep_start();
}

} // namespace ubisum
