#pragma once
#include "core/Interface.h"
#include "core/LoadResult.h"
#include "core/ResetReason.h"
#include "core/loop/CrashGuardData.h"
#include "core/loop/StartFacts.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// Read and written only by CrashGuard, only at the start.
class ICrashCounterStore : Interface {
public:
    virtual ~ICrashCounterStore() = default;

    // Found: the record under the key; its magic is still to be checked.
    virtual LoadResult<CrashGuardData> load() = 0;
    // 0: written and committed. Anything else: the platform's error code.
    virtual int32_t save(const CrashGuardData& d) = 0;
};

} // namespace ubisum
