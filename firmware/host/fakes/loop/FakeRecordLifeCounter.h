#pragma once
#include "core/loop/IRecordLifeCounter.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace ubisum::fakes {

// The NVS counter of the fault record's lives (decision 4.11): hands out
// next, next + 1, ...; broken = the store cannot be read (decision 4.13).
// insideSection, if set, says whether a critical section is open at the call:
// the board's counter writes flash, which must never happen inside one.
class FakeRecordLifeCounter : public IRecordLifeCounter {
public:
    uint32_t next = 1;
    bool broken = false;
    int calls = 0;
    std::function<bool()> insideSection;
    bool calledInsideSection = false;
    std::function<void()> onTake;   // Optional: told on every call.
    std::optional<uint32_t> takeNext() override
    {
        ++calls;
        if (onTake)
        {
            onTake();
        }
        if (insideSection && insideSection())
        {
            calledInsideSection = true;
        }
        if (broken)
            return std::nullopt;
        return next++;
    }
};

} // namespace ubisum::fakes
