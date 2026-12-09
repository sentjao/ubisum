#pragma once
#include <cstddef>
#include <cstdint>

namespace ubisum {

// Periodic jobs of the services: entries of the timer table with a service as
// owner (event loop spec 4, 5.7; decision I4). Separate from the machine's
// TimerType: a service's details do not leak into the machine (F9).
enum class ServiceTimer : uint8_t {
    BatteryCheck,  // Power service: DISCHARGED on the charger, every 5 min (11.7).
    SessionRetry,  // The sending side: the next session - now on the machine's request, or the ladder's step; one-shot.
    // New values go to the end only, and update kServiceTimerCount below.
};

constexpr const char* serviceTimerName(ServiceTimer t) {
    switch (t) {
        case ServiceTimer::BatteryCheck: return "BatteryCheck";
        case ServiceTimer::SessionRetry: return "SessionRetry";
    }
    return "?";
}

inline constexpr size_t kServiceTimerCount = static_cast<size_t>(ServiceTimer::SessionRetry) + 1;

static_assert(serviceTimerName(static_cast<ServiceTimer>(kServiceTimerCount))[0] == '?',
              "kServiceTimerCount is out of date");

} // namespace ubisum
