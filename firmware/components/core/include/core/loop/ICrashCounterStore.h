#pragma once
#include "core/Interface.h"
#include "core/ResetReason.h"
#include "core/loop/StartFacts.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// The crash counter, kept in flash (NVS): it must survive a power loss.
// formatMagic is the version of this layout: a record with another magic is
// read as if there were none. ownerImage: the image the count belongs to.
struct CrashGuardData {
    uint16_t         formatMagic    = 0;
    uint8_t          faultsInRow    = 0;
    ResetReason      lastReasons[3] = {ResetReason::PowerOn, ResetReason::PowerOn, ResetReason::PowerOn};
    ImageFingerprint ownerImage     = {};

    friend bool operator==(const CrashGuardData&, const CrashGuardData&) = default;
};
static_assert(std::is_trivially_copyable_v<CrashGuardData>);
static_assert(sizeof(CrashGuardData) == 14, "CrashGuardData layout changed: change CrashGuard::kFormatMagic too");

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
