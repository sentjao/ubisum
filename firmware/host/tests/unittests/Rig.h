#pragma once
#include "CallJournal.h"
#include "CommandEvent.h"
#include "core/StartInfo.h"
#include "core/StateMachine.h"
#include "loop/FakeFaultSink.h"
#include "services/FakeAuthorization.h"
#include "services/FakeClock.h"
#include "services/FakeCommPolicy.h"
#include "services/FakeCommandReply.h"
#include "services/FakeConfigStore.h"
#include "services/FakeDiagnostics.h"
#include "services/FakeFaultBacklog.h"
#include "services/FakeLog.h"
#include "services/FakeMotionSensor.h"
#include "services/FakeOta.h"
#include "services/FakeOutbox.h"
#include "services/FakePositioning.h"
#include "services/FakePowerStatus.h"
#include "services/FakeRetainedStore.h"
#include "services/FakeSnapshotStore.h"
#include "services/FakeTamperMonitor.h"
#include "services/FakeTimers.h"
#include <gtest/gtest.h>
#include <optional>

namespace ubisum::fakes {

// A state machine wired to fakes, plus helpers that drive it the way the
// event loop and the services would. Members are constructed in declaration
// order, so the fakes exist before the machine takes references to them.
struct Rig {
    CallJournal        journal;
    FakeClock          clock;
    FakeLog            log;
    FakeTimers         timers{journal, clock};
    FakeSnapshotStore  snapshots{journal};
    FakeRetainedStore  retained;
    FakeOutbox         outbox{journal};
    FakeMotionSensor   sensor{journal};
    FakeAuthorization  auth{journal};
    FakeTamperMonitor  tamper{journal};
    FakePositioning    positioning{journal};
    FakeCommandReply   reply{journal};
    FakeOta            ota{journal};
    FakeConfigStore    config{journal};
    FakePowerStatus    power;
    FakeDiagnostics    diagnostics;
    FakeCommPolicy     policy;
    FakeFaultBacklog   faults;
    FakeFaultSink      faultSink;

    Services services{clock, log, timers, snapshots, retained, outbox, sensor, auth, tamper,
                      positioning, reply, ota, config, power, diagnostics, policy, faults, faultSink};
    StateMachine sm{services};

    // --- Start ---

    // Power-on of a device that was never bound.
    void startFresh() {
        StartInfo info;
        sm.start(info, std::nullopt);
    }

    // A reset: the timer table and the retained data are lost, the snapshot
    // read from NVS.
    void reset(ResetReason reason = ResetReason::Brownout, bool brownoutLimit = false) {
        timers.lose();
        retained.lose();
        auth.active = 0;
        StartInfo info;
        info.kind = StartKind::ColdOrReset;
        info.resetReason = reason;
        info.brownoutLimitReached = brownoutLimit;
        sm.start(info, snapshots.load().value());
    }

    // Deep sleep and wake: RTC memory and the timer table survive.
    void deepSleepWake() {
        StartInfo info;
        info.kind = StartKind::DeepSleepWake;
        sm.start(info, snapshots.load().value());
    }

    // --- Events ---

    void handle(const Event& e) { sm.handle(e); }
    void motionStarted() { handle(Event::createMotionStarted()); }
    void motionStopped() { handle(Event::createMotionStopped()); }
    void advance(uint64_t seconds) { clock.advanceS(seconds); }

    // The timer fires at its deadline: the clock reaches it and the notice
    // arrives; the machine consumes the entry itself (H2).
    void fire(TimerType t) {
        ASSERT_TRUE(timers.armed(t)) << timerName(t) << " is not armed";
        if (timers.deadline(t) > clock.now)
        {
            clock.now = timers.deadline(t);
        }
        handle(Event::createTimer(t));
    }

    // The key service answers the current search.
    void keyFound(KeyKind kind = KeyKind::Token, KeyId keyId = 7) {
        ASSERT_NE(sm.fields().authOp, 0u) << "no key search";
        handle(Event::createMovementAllowed(sm.fields().authOp, kind, keyId));
    }
    void unverifiable() {
        ASSERT_NE(sm.fields().authOp, 0u) << "no key search";
        handle(Event::createMovementUnverifiable(sm.fields().authOp));
    }

    // A command with the next number, as the command processor delivers it.
    CmdSeq command(EventType type) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        handle(commandEvent(type, seq, sm.fields().incidentId));
        return seq;
    }
    // A close command for the given incident number.
    CmdSeq closeIncident(IncidentId incident) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        handle(Event::createCloseIncident(seq, incident));
        return seq;
    }
    CmdSeq closeStolen(IncidentId incident) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        handle(Event::createCloseStolen(seq, incident));
        return seq;
    }
    CmdSeq refused(const CommandRefusal& refusal) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        handle(Event::createRefused(seq, refusal));
        return seq;
    }

    // --- Reaching the pairs of spec 5.2, section 4.1 ---

    void toGuard() {
        startFresh();
        handle(Event::createBindingComplete());
    }
    void toCheckMoving() {
        toGuard();
        motionStarted();
    }
    // Moved 25 s, longer than consistentMovementS, then stopped.
    void toCheckStopped() {
        toCheckMoving();
        advance(25);
        motionStopped();
    }
    void toTripMoving() {
        toCheckMoving();
        keyFound();
    }
    void toTripStopped() {
        toTripMoving();
        motionStopped();
    }
    // A thief rides off: no key within the limit.
    void toIncidentMoving() {
        toCheckMoving();
        fire(TimerType::CheckLimit);
    }
    void toIncidentStopped() {
        toIncidentMoving();
        motionStopped();
    }
    void toIncidentStopped1Min() {
        toIncidentStopped();
        fire(TimerType::Still);
    }
    void toService() {
        toGuard();
        command(EventType::CmdOta);
    }

    // --- Checks ---

    uint32_t count(Counter c) const { return diagnostics[c]; }

    void expectPosition(State s, Movement m) const {
        EXPECT_EQ(stateName(sm.state()), std::string(stateName(s)));
        EXPECT_EQ(movementName(sm.movement()), std::string(movementName(m)));
    }
};

} // namespace ubisum::fakes
