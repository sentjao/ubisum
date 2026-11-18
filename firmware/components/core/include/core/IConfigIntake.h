#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ubisum {

inline constexpr size_t kConfigHashSize = 16;
using ConfigHash = std::array<uint8_t, kConfigHashSize>;

// SET_CONFIG's data, handed over by the command processor under the command's
// number before the command reaches the machine. The machine's cell then
// applies them by that number (IConfigStore::applyTrial). Implemented by the
// configuration store.
class IConfigIntake : Interface {
public:
    virtual ~IConfigIntake() = default;

    // Only keeps the data under the number; applies nothing -- the machine's
    // cell decides. Copies the bytes: they are valid only during the call.
    virtual void accept(CmdSeq seq, std::span<const uint8_t> config, const ConfigHash& hash) = 0;
};

} // namespace ubisum
