#pragma once
#include "core/ILog.h"
#include "core/numbers/INumberStore.h"
#include "core/numbers/NumberBlockState.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// A number that never repeats, reserved in blocks: the store holds "issued up
// to N", and a new block is written before its first number is issued. After
// a chip reset the rest of the block is skipped and numbering goes on from
// N + 1; after a deep sleep it goes on from where it stood. 0 is never issued.
class NumberBlock {
public:
    NumberBlock(NumberKind kind, uint32_t blockSize, INumberStore& store, NumberBlockState& state, ILog& log)
        : kind_(kind), blockSize_(blockSize), store_(store), state_(state), log_(log)
    {
    }

    // At every start, before the first number. Reads the store only when the
    // state did not outlive the start.
    void start();

    // false: the store was unreadable at the start, and nothing is issued.
    bool isAvailable() const { return state_.started && state_.available; }

    // The next number, or nothing when the numbers are unavailable.
    std::optional<uint32_t> take();

private:
    const char* name() const;

    NumberKind        kind_;
    uint32_t          blockSize_;
    INumberStore&     store_;
    NumberBlockState& state_;
    ILog&             log_;
};

} // namespace ubisum
