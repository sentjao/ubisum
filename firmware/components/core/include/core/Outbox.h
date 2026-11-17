#pragma once
#include "core/ResetReason.h"
#include "core/Snapshot.h"
#include "core/Types.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// Messages the machine puts into the outbox. POSITION is queued by the
// positioning service, ACK / NACK by ICommandReply.
enum class MessageType : uint8_t {
    Hello,
    Heartbeat,
    IncidentStart,
    IncidentClosed,
    Tamper,
    OtaReport,
    BatteryDead,
    // "A fault report is due" -- without content. The sending side freezes
    // the fault record's rows and builds the report when it sends (spec
    // change Ch3 10.1, 11.3).
    FaultReport,
};

// Why the machine says HELLO. Only a reset has a reset reason; a binding and
// leaving Depleted are not resets.
enum class HelloReason : uint8_t {
    Binding,    // Setup -> Guard: the device is bound (note 1).
    Reset,      // The restore table after a power-on or a reset.
    Recovered,  // The restore table after leaving Depleted (note 17).
    SafeMode,   // The safe-mode start path, not the machine; carries the last crash reasons.
};

// keySeenAgoS when the time of the last key is not known.
inline constexpr uint32_t kKeySeenUnknown = UINT32_MAX;

// What the machine knows about a message, its number included. Time,
// position, battery and signature are added by the outbox and the protocol.
// Each field is meaningful only for some types.
struct OutboxItem {
    MessageType   type          = MessageType::Hello;
    // Taken when the transition is decided (IOutbox::takeSeq()); 0 until then.
    ItemSeq       seq           = 0;

    // Hello, Heartbeat, BatteryDead.
    State         state         = State::Setup;
    Movement      movement      = Movement::Stopped;
    PowerMode     powerMode     = PowerMode::Normal;

    // Hello, IncidentStart, BatteryDead.
    StateReasons  reasons       = {};
    StateReason   primaryReason = StateReason::Unbound;

    // IncidentStart, IncidentClosed, Tamper; Heartbeat and BatteryDead in an
    // incident. 0 - none.
    IncidentId    incidentId    = 0;

    // IncidentStart: movement was already long enough (open question 19).
    bool          movementConfirmed = false;
    // IncidentStart: seconds since a key last answered; kKeySeenUnknown after a
    // reset or when there was no key yet. The cloud derives the "key lost"
    // hint from it; the device has no reliable wall-clock time.
    uint32_t      keySeenAgoS   = kKeySeenUnknown;

    // IncidentClosed: the reason of the state the machine went to
    // (ShortMovement, Token, Phone, ClosedByOwner).
    StateReason   closeReason   = StateReason::Unbound;
    KeyKind       keyKind       = KeyKind::None;  // Closed by a key.
    KeyId         keyId         = 0;
    uint32_t      movementDurationMs = 0;         // Closed as a short movement.

    Antenna       antenna       = Antenna::A;          // Tamper.
    OtaOutcome    ota           = OtaOutcome::Success; // OtaReport.
    HelloReason   helloReason   = HelloReason::Reset;  // Hello.
    ResetReason   resetReason   = ResetReason::Other;  // Hello, only when helloReason is Reset.
    DepletedCause depletedCause = DepletedCause::None; // BatteryDead, Hello.
};
static_assert(std::is_trivially_copyable_v<OutboxItem>);

const char* messageName(MessageType t);
const char* helloReasonName(HelloReason r);

} // namespace ubisum
