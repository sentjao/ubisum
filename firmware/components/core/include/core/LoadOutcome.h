#pragma once
#include <cstdint>

namespace ubisum {

// What reading one stored record found.
enum class LoadOutcome : uint8_t {
    Found,    // A record of this layout under the key; what it holds is still to be checked by the reader.
    Absent,   // No record: a clean chip, another layout, or a damaged record the store dropped.
    Failed,   // The store cannot be read.
};

} // namespace ubisum
