#include "platform/EspDeepSleep.h"
#include "esp_sleep.h"
#include <cstdio>
#include <unistd.h>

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

// The wake sources the plan asks for that this build does not set up yet,
// "motion, tamper 0x3, PMU"; "none" when the plan asks for none of them.
void notArmedNames(const SleepPlan& plan, char* out, size_t size)
{
    char tamper[24] = "";
    if (plan.tamperMask() != 0)
    {
        std::snprintf(tamper, sizeof tamper, "tamper 0x%x", static_cast<unsigned>(plan.tamperMask()));
    }
    const char* parts[] = {plan.motion() ? "motion" : "", tamper, plan.pmu() ? "PMU" : ""};
    size_t used = 0;
    out[0] = '\0';
    for (const char* part : parts)
    {
        if (part[0] == '\0')
            continue;
        const int n = std::snprintf(out + used, size - used, "%s%s", used == 0 ? "" : ", ", part);
        if (n < 0 || static_cast<size_t>(n) >= size - used)
            break;
        used += static_cast<size_t>(n);
    }
    if (used == 0)
    {
        std::snprintf(out, size, "none");
    }
}

} // namespace

bool EspDeepSleep::tryDeepSleep(const SleepPlan& plan)
{
    if (plan.reason() == SleepReason::Regular && !check_.closeAndCheck(plan))
        return false;

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    char notArmed[64];
    notArmedNames(plan, notArmed, sizeof notArmed);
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
        const uint64_t sleepS = sleepUs / 1'000'000;
        const uint64_t wakeUs = nowUs + sleepUs;
        log_.info(kTag,
                  "deep sleep (%s): timer in %llu h %02u min %02u.%03u s, wake at rtc %llu.%03u s; "
                  "not armed in this build: %s",
                  planName(plan.reason()), static_cast<unsigned long long>(sleepS / 3600),
                  static_cast<unsigned>((sleepS / 60) % 60), static_cast<unsigned>(sleepS % 60),
                  static_cast<unsigned>((sleepUs / 1'000) % 1'000), static_cast<unsigned long long>(wakeUs / 1'000'000),
                  static_cast<unsigned>((wakeUs / 1'000) % 1'000), notArmed);
    }
    else
    {
        log_.warn(kTag, "deep sleep (%s): NO WAKE SOURCE, only a reset wakes the chip; not armed in this build: %s",
                  planName(plan.reason()), notArmed);
    }
    // The stream's buffer goes to the console drivers; fsync then waits until
    // the USB host has taken the last line (at most 50 ms, and not at all with
    // no host attached). UART output is drained by the deep-sleep entry itself.
    fflush(stdout);
    fsync(fileno(stdout));
    esp_deep_sleep_start();
}

} // namespace ubisum
