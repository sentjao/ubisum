#pragma once
#include "core/loop/ICrashCounterStore.h"
#include "esp_err.h"
#include <cstddef>

namespace ubisum {

// What a read of one record from NVS means.
class NvsReadMapper {
public:
    NvsReadMapper() = delete;

    // `code` and `length`: what nvs_get_blob() returned and the length it
    // reported; `expected`: the size of the record of this layout.
    //   - Found: a record of the expected length; its magic is still to be
    //     checked by the reader.
    //   - Absent: no record, or a record of another layout under the key.
    //     NVS itself drops a record whose checksum is wrong and then answers
    //     "not found": a damaged record reads as absent, and cannot be told
    //     from a clean chip.
    //   - Failed: the store cannot be read.
    static CrashCounterLoad::Outcome fromRead(esp_err_t code, size_t length, size_t expected);
};

} // namespace ubisum
