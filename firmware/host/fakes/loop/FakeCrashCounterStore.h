#pragma once
#include "core/loop/CrashGuardData.h"
#include "core/loop/ICrashCounterStore.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace ubisum::fakes {

// The crash counter in NVS. The next `failWrites` writes fail; a set
// `loadError` makes every read fail.
class FakeCrashCounterStore : public ICrashCounterStore {
public:
    std::optional<CrashGuardData> stored;
    std::optional<int32_t>        loadError;
    int     failWrites = 0;
    int32_t writeError = 0x1105;
    int     loads = 0;
    int     saves = 0;   // Attempts, failed ones too.
    std::function<void()> onLoad;   // Optional: told on every read.

    LoadResult<CrashGuardData> load() override
    {
        ++loads;
        if (onLoad)
        {
            onLoad();
        }
        if (loadError)
            return LoadResult<CrashGuardData>::failed(*loadError);
        if (stored)
            return LoadResult<CrashGuardData>::found(*stored);
        return LoadResult<CrashGuardData>::absent();
    }
    int32_t save(const CrashGuardData& d) override
    {
        ++saves;
        if (failWrites > 0)
        {
            --failWrites;
            return writeError;
        }
        stored = d;
        return 0;
    }
};

} // namespace ubisum::fakes
