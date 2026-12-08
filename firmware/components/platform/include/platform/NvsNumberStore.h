#pragma once
#include "core/ILog.h"
#include "core/numbers/INumberStore.h"
#include "esp_err.h"

namespace ubisum {

// The numbers in the main NVS, namespace "ubisum": one 4-byte record each.
// NVS is opened once by app_main; `nvsStatus` is what that gave.
class NvsNumberStore : public INumberStore {
public:
    NvsNumberStore(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    LoadOutcome load(NumberKind kind, uint32_t& value) override;
    bool save(NumberKind kind, uint32_t value) override;

private:
    esp_err_t nvsStatus_;
    ILog&     log_;
};

} // namespace ubisum
