#pragma once
#include <cstdint>

namespace ubisum {

// Монотонное время (HLD §4.1): идёт и в глубоком сне, 64 бита.
// Интерфейс — чтобы бизнес-логика не знала про esp_timer_get_time().
class IClock {
public:
    virtual ~IClock() = default;
    virtual uint64_t nowMonotonicUs() const = 0;
};

} // namespace ubisum
