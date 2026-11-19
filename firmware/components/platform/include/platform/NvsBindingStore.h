#pragma once
#include "core/ILog.h"
#include "esp_err.h"

namespace ubisum {

// Whether the device is bound: a record in NVS, written once in the device's
// life, after the first binding; erasing the flash removes it. Used by the
// binding stub until onboarding keeps the real binding.
class NvsBindingStore {
public:
    NvsBindingStore(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    // false when the record is missing, or cannot be read (logged): a missed
    // lost snapshot is better than a false urgent one.
    bool isBound() const;

    // A failed write is logged; the next start reads "not bound" again.
    void markBound();

private:
    esp_err_t nvsStatus_;
    ILog&     log_;
};

} // namespace ubisum
