#pragma once
#include "core/Config.h"
#include <array>
#include <cstdint>
#include <optional>

namespace ubisum {

// The retry's delays after the 1st ... 7th failed exchange in a row. Past the
// end there is no retry: the next attempt is the next session the machine
// asks for.
class RetryLadder {
public:
    static constexpr std::array<uint64_t, 7> kDelaysUs{minutesToUs(1),  minutesToUs(2),  minutesToUs(5),  minutesToUs(15),
                                                        minutesToUs(30), minutesToUs(60), minutesToUs(120)};

    // Nothing for 0 failures (a signed answer arms no retry) and past the end.
    static constexpr std::optional<uint64_t> delayAfter(uint32_t failuresInARow)
    {
        if (failuresInARow == 0 || failuresInARow > kDelaysUs.size())
            return std::nullopt;
        return kDelaysUs[failuresInARow - 1];
    }
};

} // namespace ubisum
