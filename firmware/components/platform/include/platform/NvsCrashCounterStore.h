#pragma once
#include "core/ILog.h"
#include "core/loop/ICrashCounterStore.h"
#include "esp_err.h"
#include <cstdint>

namespace ubisum {

// The crash counter. Read and written only by the crash guard, at the start.
class NvsCrashCounterStore : public ICrashCounterStore {
public:
    NvsCrashCounterStore(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    LoadResult<CrashGuardData> load() override;
    // 0 only after the commit.
    int32_t save(const CrashGuardData& d) override;

private:
    esp_err_t nvsStatus_;
    ILog&     log_;
};

} // namespace ubisum
