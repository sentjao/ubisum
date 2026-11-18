#pragma once
// What one outcome of a cell of the Sibyl's matrix looks like from outside,
// checked the same way by both passes: the machine alone and the machine in
// the real event loop. Each pass takes a Trace before the event and an After
// trace behind it in its own rig; mismatch() compares them with the outcome.

#include "CallJournal.h"
#include "MatrixSibylla.h"
#include "core/Config.h"
#include "core/Types.h"
#include "services/FakeCommPolicy.h"

#include <cstdint>
#include <optional>
#include <string>

namespace ubisum::sibylla {

// The position and the counters, before and after the event.
struct Trace {
    State     state = State::Setup;
    Movement  movement = Movement::Stopped;
    PowerMode power = PowerMode::Normal;
    bool      charged = false;          // The Charged reason is in the set.
    uint32_t  ignored = 0;              // IgnoredEvents.
    uint32_t  violations = 0;           // ContractViolation rows of a command in Depleted.
    uint32_t  commandsInDepleted = 0;   // The processor's counter: the machine never moves it.
    CmdSeq    lastCmdSeq = 0;
    uint64_t  stateEnteredUs = 0;
};

// What only the "after" side needs: the calls of the event and the timers a
// sending cell re-arms.
struct After {
    Trace                   trace;
    const CallJournal*      journal = nullptr;
    uint64_t                nowUs = 0;
    std::optional<uint64_t> heartbeatDeadlineUs;     // Nothing: not armed.
    std::optional<uint64_t> faultReportDeadlineUs;   // Nothing: not armed.
};

inline bool isCommand(Ev e)
{
    return e == Ev::CmdStolen || e == Ev::CmdCloseIncident || e == Ev::CmdSetConfig || e == Ev::CmdOta ||
           e == Ev::CmdCloseStolen || e == Ev::CmdRefused;
}

inline bool endsWith(const std::string& s, const std::string& tail)
{
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

inline const RestoreExpect* restoreOf(Col frozenIn)
{
    for (const RestoreExpect& r : kRestore)
    {
        if (r.col == frozenIn)
            return &r;
    }
    return nullptr;
}

// Empty if the event led to the outcome; otherwise what differs. `frozenIn` is
// the pair a Depleted column was reached from.
inline std::string mismatch(const Outcome& o, Ev ev, Col frozenIn, const Trace& b, const After& a)
{
    const Trace& t = a.trace;
    const CallJournal& j = *a.journal;
    std::string out;
    const auto need = [&](bool ok, const std::string& what) {
        if (!ok)
        {
            out += what + "; ";
        }
    };
    const auto samePosition = [&] {
        need(t.state == b.state, std::string("state ") + stateName(t.state) + ", expected " + stateName(b.state));
        need(t.movement == b.movement,
             std::string("movement ") + movementName(t.movement) + ", expected " + movementName(b.movement));
    };
    const auto position = [&](State s, Movement m) {
        need(t.state == s, std::string("state ") + stateName(t.state) + ", expected " + stateName(s));
        need(t.movement == m, std::string("movement ") + movementName(t.movement) + ", expected " + movementName(m));
    };
    const auto handled = [&] { need(t.ignored == b.ignored, "counted as Ign"); };
    const auto normal = [&] { need(t.power == PowerMode::Normal, "not in Normal"); };
    const auto noCalls = [&] { need(j.calls.empty(), "calls:\n" + j.dump()); };

    switch (o.kind) {
        case Outcome::None:
            need(false, "no outcome");
            break;
        case Outcome::Ign:
            need(t.ignored == b.ignored + 1, "not counted as Ign");
            need(t.power == b.power, "the power mode changed");
            need(t.lastCmdSeq == b.lastCmdSeq, "a command accepted while ignored");
            samePosition();
            noCalls();
            break;
        case Outcome::Same:
            handled();
            normal();
            samePosition();
            break;
        case Outcome::Go:
            handled();
            normal();
            position(o.state, o.movement);
            break;
        case Outcome::Move:
            handled();
            normal();
            position(b.state, o.movement);
            need(t.stateEnteredUs == b.stateEnteredUs, "a transition instead of a change of movement");
            break;
        case Outcome::ToDepleted:
            need(t.power == PowerMode::Depleted, "not in Depleted");
            samePosition();
            break;
        case Outcome::Restore:
            if (const RestoreExpect* r = restoreOf(frozenIn))
            {
                normal();
                position(r->state, r->movement);
                if (r->state == State::Guard)
                {
                    need(t.charged, "Guard without the Charged reason");
                }
            }
            else
            {
                need(false, "no restore row");
            }
            break;
        case Outcome::Violation:
            // Not an Ign cell either. IgnoredEvents is checked by each pass
            // itself: here the cell's own Ign cannot be told from the Ign of
            // the FaultRecorded its row rings in the loop.
            need(t.power == PowerMode::Depleted, "not in Depleted");
            need(t.violations == b.violations + 1, "no contract violation recorded");
            need(t.lastCmdSeq == b.lastCmdSeq, "the command was accepted");
            samePosition();
            noCalls();
            break;
        case Outcome::Reboot:
            need(j.has("reboot()"), "no reboot:\n" + j.dump());
            break;
    }

    // A command that reaches a cell is accepted, whatever the cell does with
    // it: the counter moves to its number in the same write as the snapshot,
    // and exactly one reply goes to that number -- an ACK, or a NACK with the
    // reason the cell gives. Ignored in Setup and refused as a violation in
    // Depleted it is not accepted (checked above).
    if (o.kind != Outcome::Violation)
    {
        need(t.violations == b.violations, "a contract violation recorded");
    }
    need(t.commandsInDepleted == b.commandsInDepleted, "the machine counted CommandsInDepleted");
    if (isCommand(ev) && o.kind != Outcome::Ign && o.kind != Outcome::Violation)
    {
        const CmdSeq seq = b.lastCmdSeq + 1;
        const std::string number = std::to_string(seq);
        need(t.lastCmdSeq == seq, "the command was not accepted");
        bool written = false;
        for (const std::string& call : j.calls)
        {
            if (call.rfind("persist(", 0) == 0 && endsWith(call, " cmd=" + number + ")"))
            {
                written = true;
            }
        }
        need(written, "the command's number is not in the snapshot:\n" + j.dump());
        const int replies = j.countOf("ack(") + j.countOf("nack(");
        need(replies == 1, std::to_string(replies) + " replies:\n" + j.dump());
        if (o.say == Outcome::Nack)
        {
            bool named = false;
            for (unsigned r = 0; r < 8; ++r)
            {
                if ((o.nackReasons & (1u << r)) != 0 &&
                    j.has("nack(" + number + "," + nackReasonName(static_cast<NackReason>(r)) + ")"))
                {
                    named = true;
                }
            }
            need(named, "no NACK to " + number + " with the cell's reason:\n" + j.dump());
        }
        else
        {
            need(j.has("ack(" + number + ")"), "no ACK to " + number + ":\n" + j.dump());
        }
    }

    if (o.kind != Outcome::Same)
        return out;

    const bool heartbeat = ev == Ev::Heartbeat;
    const std::optional<uint64_t> deadline = heartbeat ? a.heartbeatDeadlineUs : a.faultReportDeadlineUs;
    switch (o.say) {
        case Outcome::Nothing:
            break;
        case Outcome::Send:
        {
            const uint64_t intervalUs =
                heartbeat ? fakes::FakeCommPolicy::kHeartbeatUs : MachineConfig{}.faultReportMinIntervalUs;
            need(j.inOrder({heartbeat ? "enqueue(Heartbeat" : "enqueue(FaultReport", "requestSession()"}),
                 "not sent:\n" + j.dump());
            need(deadline.has_value() && *deadline == a.nowUs + intervalUs, "not re-armed a full interval ahead");
            break;
        }
        case Outcome::Postpone:
            noCalls();
            need(!deadline.has_value(), "re-armed: a postponed notice stays unarmed");
            break;
        case Outcome::Ack:
        case Outcome::Nack:
            break;   // The command rule above.
    }
    return out;
}

} // namespace ubisum::sibylla
