#pragma once
#include "core/ILog.h"
#include "core/loop/IRecordLifeCounter.h"
#include "esp_err.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The number of the fault record's lives. The next number is stored and
// committed before it is handed out.
class NvsRecordLifeCounter : public IRecordLifeCounter {
public:
    NvsRecordLifeCounter(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    std::optional<uint32_t> takeNext() override;

private:
    esp_err_t nvsStatus_;
    ILog&     log_;
};

} // namespace ubisum
