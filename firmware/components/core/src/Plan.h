#pragma once
#include "core/ICommandReply.h"
#include "core/Outbox.h"
#include "core/Timers.h"
#include "core/Types.h"
#include <array>
#include <cstdint>

namespace ubisum {

// The transition plan (state machine spec, part II, section 18.4).
//
// A cell does not call services with side effects itself: it records them
// here through Ctx. StateMachine::commit() then executes the plan in the one
// order of spec 5.2, section 9.4, whatever order the cell recorded things
// in. Like a Unit of Work: changes are collected and flushed by one commit in
// a fixed order. Fixed capacity, no heap; lives on the stack for one event.
struct Plan {
    static constexpr size_t kMaxMessages = 3;  // INCIDENT_START + TAMPER + one more.
    static constexpr size_t kMaxArms     = 12;

    struct TimerArm {
        TimerType type;
        uint64_t  delayUs;
    };

    enum class Reply : uint8_t { None, Ack, Nack };

    // Step 1: exit actions, cancellations.
    AuthOp   cancelAuth        = 0;
    bool     abortUpdate       = false;
    bool     cancelPositioning = false;
    bool     cancelAllTimers   = false;
    uint32_t cancelTimers      = 0;  // Bit per TimerType.

    // Step 3.
    bool retireLoops = false;

    // Step 4 (the snapshot) needs no record: commit() compares it with the
    // last one written.

    // Step 5: messages and the command reply.
    std::array<OutboxItem, kMaxMessages> messages{};
    uint8_t    messageCount = 0;
    Reply      reply        = Reply::None;
    CmdSeq     replySeq     = 0;
    ItemSeq    replyItem    = 0;   // The outcome's own item number, taken at step 2.
    CommandRefusal refusal{};   // Nack.

    // Step 6: entry actions, timers, operations. The sensor mode is derived
    // from the axes by commit().
    std::array<TimerArm, kMaxArms> arms{};
    uint8_t armCount            = 0;
    AuthOp  requestCheck        = 0;
    bool    captureParkingPoint = false;
    bool    requestTrackPoint   = false;
    bool    startUpdate         = false;
    CmdSeq  startUpdateSeq      = 0;

    // Step 7 and after.
    bool session = false;
    bool reboot  = false;

    static constexpr uint32_t bit(TimerType t) { return 1u << timerIndex(t); }

    const TimerArm* findArm(TimerType t) const {
        for (uint8_t i = 0; i < armCount; ++i)
            if (arms[i].type == t) return &arms[i];
        return nullptr;
    }

    void removeArm(TimerType t) {
        for (uint8_t i = 0; i < armCount; ++i) {
            if (arms[i].type == t) {
                // Shift, not swap: the order of arming stays as recorded.
                for (uint8_t j = i; j + 1 < armCount; ++j) arms[j] = arms[j + 1];
                --armCount;
                return;
            }
        }
    }
};

// The plan lives on the stack of the event loop task for one event; its size
// counts for that stack (part II, 18.7).
static_assert(sizeof(Plan) <= 512, "the transition plan grew: check the event loop stack");

} // namespace ubisum
