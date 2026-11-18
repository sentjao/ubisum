#pragma once
#include "core/Interface.h"
#include "core/ResetReason.h"
#include "core/loop/CrashGuardData.h"
#include "core/loop/StartFacts.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// What reading the stored counter gave. Failed carries the platform's error
// code (an esp_err_t on the board).
struct CrashCounterLoad {
    enum class Outcome : uint8_t {
        Found,    // A record under the key; its magic is still to be checked.
        Absent,   // No record: a clean chip, an older layout, or a damaged record the store dropped.
        Failed,   // The store cannot be read.
    };

    Outcome        outcome   = Outcome::Absent;
    CrashGuardData data      = {};
    int32_t        errorCode = 0;

    static CrashCounterLoad found(const CrashGuardData& d) { return CrashCounterLoad{Outcome::Found, d, 0}; }
    static CrashCounterLoad absent() { return CrashCounterLoad{Outcome::Absent, {}, 0}; }
    static CrashCounterLoad failed(int32_t code) { return CrashCounterLoad{Outcome::Failed, {}, code}; }
};

// Read and written only by CrashGuard, only at the start.
class ICrashCounterStore : Interface {
public:
    virtual ~ICrashCounterStore() = default;

    virtual CrashCounterLoad load() = 0;
    // 0: written and committed. Anything else: the platform's error code.
    virtual int32_t save(const CrashGuardData& d) = 0;
};

} // namespace ubisum
