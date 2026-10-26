#pragma once
#include "core/loop/LoopConfig.h"
#include <cassert>
#include <cstdint>
#include <optional>
#include <type_traits>

namespace ubisum {

// Why the device is going to sleep (decision F4).
enum class SleepReason : uint8_t {
    Regular,    // Nothing to do; ordinary deep sleep.
    Forced,     // A guard tripped: the device is misbehaving (safety layer 2/3).
    SafeMode,   // Fault loop: CrashGuard put us here.
};

// Which guard produced a forced sleep; goes into the fault record and the log.
enum class ForcedCause : uint8_t {
    None,
    IdleLimit,          // Awake with nothing busy for too long (maxIdleUs).
    AwakeInPositionLimit,  // Awake too long here in this wake-up (maxAwakeInPositionUs).
    StateDurationLimit, // In this position too long (maxStateDurationUs).
    OperationStuck,     // A service did not recover after its timeout.
};

// What will wake the device (decision F4, F5, H9). Built ONLY through the three
// factories below, so an incoherent plan -- e.g. a forcedCause on a Regular
// plan, or motion/tamper wake on a Forced plan -- cannot be constructed
// (decision A1 of code review 1). Exceptions are off, so a validating throwing
// ctor is not an option; named factories make the illegal states unreachable
// instead, the same way `Event` is built.
class SleepPlan {
public:
    // Ordinary deep sleep: wake on the timer (if any), motion by position, the
    // tamper mask, and always the PMU. Empty wakeAtUs = PMU-only (H9).
    static SleepPlan regular(std::optional<uint64_t> wakeAtUs, bool motion, uint32_t tamperMask) {
        SleepPlan p;
        p.reason_     = SleepReason::Regular;
        p.wakeAtUs_   = wakeAtUs;
        p.motion_     = motion;
        p.tamperMask_ = tamperMask;
        return p;
    }

    // Emergency exit: wake only on the pause timer and the PMU; motion/tamper
    // stay off (decision F5). A cause is mandatory.
    static SleepPlan forced(ForcedCause cause, uint64_t wakeAtUs) {
        assert(cause != ForcedCause::None);
        SleepPlan p;
        p.reason_      = SleepReason::Forced;
        p.forcedCause_ = cause;
        p.wakeAtUs_    = wakeAtUs;
        return p;
    }

    // Safe mode (fault loop): like Forced for wake sources, no cause.
    static SleepPlan safeMode(uint64_t wakeAtUs) {
        SleepPlan p;
        p.reason_   = SleepReason::SafeMode;
        p.wakeAtUs_ = wakeAtUs;
        return p;
    }

    SleepReason             reason() const      { return reason_; }
    ForcedCause             forcedCause() const  { return forcedCause_; }
    std::optional<uint64_t> wakeAtUs() const     { return wakeAtUs_; }
    bool                    motion() const       { return motion_; }
    uint32_t                tamperMask() const   { return tamperMask_; }
    bool                    pmu() const          { return pmu_; }

private:
    SleepPlan() = default;  // factories only

    SleepReason reason_      = SleepReason::Regular;
    ForcedCause forcedCause_ = ForcedCause::None;
    std::optional<uint64_t> wakeAtUs_;
    bool     motion_     = false;  // Regular only, by position (HLD section 6.3).
    uint32_t tamperMask_ = 0;      // Regular only.
    bool     pmu_        = true;   // Always, in all three kinds (decision F5, F17).
};

// Still a plain value that crosses the core/platform boundary by copy: adding a
// ctor does not break trivial copyability (copy/move/dtor stay trivial).
static_assert(std::is_trivially_copyable_v<SleepPlan>);

// Deep sleep costs a full boot; a wake-up this soon is cheaper to wait out
// (decision F2, G4). The platform's last check (ISleep::tryDeepSleep) calls
// this same function, so the rule cannot drift.
inline bool tooSoonForDeepSleep(uint64_t wakeAtUs, uint64_t nowUs) {
    return wakeAtUs <= nowUs + kMinSleepUs;
}

} // namespace ubisum
