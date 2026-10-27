#pragma once
// The whole core as app_main wires it (event loop spec 6, 9.1, 11, 15;
// part II, A5b): the REAL StateMachine inside the REAL EventLoop, with the
// real TimerService, ports, activity registry, sleep gate, both planners and
// LastSleepCheck. Only the outside world is faked: flash (NVS), RTC memory,
// the radio and the services behind the machine's interfaces, the clock.
//
// Two lifetimes, as on the board:
//   - World: what survives -- NVS (the snapshot, the fault record's life
//     counter) always; RTC memory (the timer table, the retained data, the
//     forced-sleep mark) through a deep sleep but not a reset; the fault
//     record (RTC-no-init) through a reset too. The clock and the journal of
//     the fakes go on too.
//   - Assembly: one life of app_main, from boot to sleep. RAM: the ports, the
//     loop, the machine object. A deep sleep or a reset is a new Assembly on
//     the same World.
//
// Time is virtual. The loop waits through IWakeSignal; in the single-threaded
// rig the wait moves the clock to the moment the loop asked for or to the
// one-shot alarm the timer service set, whichever is earlier -- what the
// board's wait does. run() stops at a horizon: the loop is still awake then,
// and the test looks at it. Stopping is a C++ exception thrown from the wait
// and caught in run(): the loop is between passes there, so nothing is half
// done. (Tests only; the core does not use exceptions.)
//
// The threaded rig (Options::threaded) uses the host's real doorbell, gate and
// task identity, so a service can run an operation on its own thread while the
// loop waits for it. It does not move time.

#include "CallJournal.h"
#include "FakeServices.h"
#include "LoopFakes.h"
#include "core/StateMachine.h"
#include "core/loop/EventLoop.h"
#include "core/loop/EventPorts.h"
#include "core/loop/FaultRecorder.h"
#include "core/loop/ForcedSleepPlanner.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/LastSleepCheck.h"
#include "core/loop/RegularSleepPlanner.h"
#include "core/loop/TimerService.h"
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ubisum {

inline constexpr uint64_t kAsmSec = 1'000'000ULL;

// What survives a life. Members in declaration order: the journal first.
struct World {
    CallJournal       journal;
    FakeLoopClock     clock;
    // NVS: survives everything.
    FakeSnapshotStore nvs{journal};
    // RTC memory: survives a deep sleep, lost on a reset.
    TimerTableData    rtc;
    FakeRetainedStore retained;
    ForcedSleepData   forcedSleep;
    // RTC-no-init: the fault record survives a reset as well (decision F11);
    // only a power loss wipes it (losePower). Its life counter is in NVS.
    FaultRecordData       faultRecord;
    Breadcrumb            faultCrumb;
    FakeRecordLifeCounter faultLives;
    // What left the device, and the counters, kept across lives so that a
    // test sees the whole story.
    FakeOutbox        outbox{journal};
    FakeDiagnostics   diagnostics;

    World() { clock.now = 1'000'000'000ULL; }  // Not zero: catches "0 means unset".

    // A reset: RTC memory is gone (the timer table is cleared on the reset
    // path by the timer service itself, spec 6 step 7).
    void loseRtc() {
        rtc = TimerTableData{};
        retained.lose();
        forcedSleep = ForcedSleepData{};
    }

    // A power loss: all of RTC memory, the fault record included.
    void losePower() {
        loseRtc();
        const FaultRecordData emptyRecord;   // Named: see losePower() in test_faultrecorder.cpp.
        faultRecord = emptyRecord;
        const Breadcrumb emptyCrumb;
        faultCrumb = emptyCrumb;
    }
};

// The fault port (event loop spec 9.1): a flag, last in the walk. Several
// faults merge into one FaultRecorded; the machine asks the record what it
// holds. A stand-in for the real port of item B.
class FaultFlagPort : public IEventPort {
public:
    explicit FaultFlagPort(FaultRecorder& recorder) : recorder_(recorder) {}
    std::optional<Event> take() override {
        if (!recorder_.isPending())
            return std::nullopt;
        recorder_.clearPending();
        return Event::createFaultRecorded();
    }
    bool nonEmpty() const override { return recorder_.isPending(); }
    bool owns(EventType t) const override { return t == EventType::FaultRecorded; }

private:
    FaultRecorder& recorder_;
};

// The comm policy of FakeServices.h with a settable HEARTBEAT interval.
class AssemblyPolicy : public ICommPolicy {
public:
    uint64_t heartbeatUs = FakeCommPolicy::kHeartbeatUs;
    std::optional<uint64_t> gnssDelayUs(const CommContext& c) const override { return base_.gnssDelayUs(c); }
    std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const override {
        return base_.incidentTxDelayUs(c);
    }
    uint64_t heartbeatIntervalUs(const CommContext&) const override { return heartbeatUs; }

private:
    FakeCommPolicy base_;
};

using KeyPort = CircularEventPort<1, PortKind::Message>;

// Thrown by a test hook (e.g. FakeBreadcrumb::onBegin) to cut the power at
// that moment; run() catches it and the life is over: the test boots the next
// one on the same World after World::loseRtc().
struct PowerCut {};

// The real timer port, with a count of the notices the loop took, per type:
// how often the machine saw each timer.
class TimerPortTap : public IEventPort {
public:
    explicit TimerPortTap(IEventPort& inner) : inner_(inner) {}
    std::array<int, kTimerTypeCount> taken{};
    std::optional<Event> take() override {
        std::optional<Event> e = inner_.take();
        if (e)
        {
            ++taken[timerIndex(e->timer().type)];
        }
        return e;
    }
    bool nonEmpty() const override { return inner_.nonEmpty(); }
    bool owns(EventType t) const override { return inner_.owns(t); }
    void delivered(const Event& e) override { inner_.delivered(e); }
    int operator[](TimerType t) const { return taken[timerIndex(t)]; }

private:
    IEventPort& inner_;
};

// The key search service: an ActivitySource (A4) behind the machine's
// IMovementAuthorization. The machine orders a search; the test answers for
// the service, and the answer is posted inside one KeySearch operation, before
// its end, as the base class guarantees. Calls are journaled like
// FakeAuthorization's.
class KeySearchService : public ActivitySource, public IMovementAuthorization {
public:
    static constexpr uint64_t kLimitUs = 60 * kAsmSec;

    KeySearchService(const ActivityDeps& deps, IOpLock& lock, KeyPort& port, CallJournal& j)
        : ActivitySource(deps, lock), port_(port), j_(j)
    {
    }

    // IMovementAuthorization
    void requestCheck(AuthOp op) override {
        j_.add("requestCheck(%u)", op);
        order_ = op;
    }
    void cancel(AuthOp op) override {
        j_.add("cancelCheck(%u)", op);
        if (order_ == op)
        {
            order_ = 0;
        }
        requestCancel();
    }

    // The machine's view: a search ordered and not cancelled or answered.
    AuthOp order() const { return order_; }

    // The service answers the current order.
    void answerFound(KeyKind kind = KeyKind::Token, KeyId keyId = 7) {
        const AuthOp op = order_;
        ASSERT_NE(op, 0u) << "no key search ordered";
        runOperation(OperationKind::KeySearch, kLimitUs,
                     [&](OpToken) { port_.post(Event::createMovementAllowed(op, kind, keyId)); });
        order_ = 0;
    }
    void answerUnverifiable() {
        const AuthOp op = order_;
        ASSERT_NE(op, 0u) << "no key search ordered";
        runOperation(OperationKind::KeySearch, kLimitUs,
                     [&](OpToken) { port_.post(Event::createMovementUnverifiable(op)); });
        order_ = 0;
    }

    // Threaded rig: one KeySearch operation that stays open -- a radio scan
    // still winding down -- until release(). Runs on the caller's thread.
    void holdOperationOpen() {
        runOperation(OperationKind::KeySearch, kLimitUs, [&](OpToken) {
            std::unique_lock<std::mutex> g(m_);
            open_ = true;
            cv_.notify_all();
            cv_.wait(g, [&] { return released_; });
        });
    }
    void waitUntilOpen() {
        std::unique_lock<std::mutex> g(m_);
        cv_.wait(g, [&] { return open_; });
    }
    void release() {
        { std::lock_guard<std::mutex> g(m_); released_ = true; }
        cv_.notify_all();
    }

protected:
    void onStart() override {}

private:
    KeyPort&     port_;
    CallJournal& j_;
    AuthOp       order_ = 0;

    std::mutex              m_;
    std::condition_variable cv_;
    bool open_ = false, released_ = false;
};

// The power service's periodic job (BatteryCheck): the timer service needs an
// owner for every service job before start(). With a period it measures and
// re-arms; without one it never runs.
class BatteryService : public ActivitySource, public IServiceTimerSink {
public:
    BatteryService(const ActivityDeps& deps, IOpLock& lock, IServiceTimers& timers)
        : ActivitySource(deps, lock), timers_(timers)
    {
    }
    std::optional<uint64_t> periodUs;
    bool order = false;  // The order bit (spec 5.8 p. 8).
    int  measurements = 0;

    void onServiceTimerDue(ServiceTimer) override { order = true; }
    // The service's own task: runs the job, if ordered.
    void serviceTask() {
        if (!order)
            return;
        order = false;
        runOperation(OperationKind::BatteryCheck, 10 * kAsmSec, [&](OpToken) {
            if (!timers_.consume(ServiceTimer::BatteryCheck))
                return;
            ++measurements;
            if (periodUs)
            {
                timers_.arm(ServiceTimer::BatteryCheck, *periodUs);
            }
        });
    }

protected:
    void onStart() override {}

private:
    IServiceTimers& timers_;
};

// One life of app_main.
class Assembly {
public:
    struct Options {
        bool threaded = false;
        uint64_t heartbeatUs = FakeCommPolicy::kHeartbeatUs;
        std::optional<uint64_t> batteryPeriodUs;  // Set: the job runs and re-arms.
        bool externalPower = false;
        // Reset path only: the power service arms its job before the timer
        // service starts (as test_composition's app_main does).
        bool armBatteryOnReset = false;
    };

    // Boots: services first, the timer service last among them (J10), then
    // the machine from NVS. Before a reset boot the test calls
    // World::loseRtc(): RTC memory does not survive it.
    Assembly(World& w, StartInfo info, Options o) : w(w), opts_(o),
        gateSync_(o.threaded ? static_cast<IGateSync&>(hostGate_) : fakeGate_),
        tasks_(o.threaded ? static_cast<ITaskIdentity&>(threadTasks_) : fakeTasks_),
        wake_(o.threaded ? static_cast<IWakeSignal&>(hostWake) : fakeWake)
    {
        // The fault record first: every fault source starts after it. The
        // loop's, the registry's and the timer service's faults reach it
        // through the fake sink, which also keeps them for the tests (M5).
        recorder.initialize();
        faults.forwardTo = &recorder;
        faults.forwardHealthTo = &recorder;
        for (IEventPort* p : std::initializer_list<IEventPort*>{
                 &binding, &motion, &key, &tamperA, &tamperB, &batteryLow, &batteryReserve,
                 &batteryRecovered, &externalPower, &otaPort, &commands, &timerTap, &faultPort})
        {
            ports.add(*p);
        }
        policy.heartbeatUs = o.heartbeatUs;
        external.external = o.externalPower;
        battery.periodUs = o.batteryPeriodUs;

        ts.bindOwner(ServiceTimer::BatteryCheck, battery, battery);
        const bool resetPath = info.kind == StartKind::ColdOrReset;
        if (resetPath)
        {
            ts.clearOnResetPath();
        }
        battery.start();
        auth.start();
        if (resetPath && o.armBatteryOnReset && o.batteryPeriodUs)
        {
            ts.arm(ServiceTimer::BatteryCheck, *o.batteryPeriodUs);
        }
        ts.start();
        sm.start(info, w.nvs.load());
    }

    // The end of a life in the rig is the destruction of this object; on the
    // board the chip just sleeps or resets and nothing is destroyed. The
    // sources registered with the loop report "destroyed after loop start"
    // (P7) as they go -- a rig artefact, kept out of the World's fault record.
    // The destructor body runs before the members are destroyed.
    ~Assembly()
    {
        faults.forwardTo = nullptr;
        faults.forwardHealthTo = nullptr;
    }

    Assembly(const Assembly&) = delete;
    Assembly& operator=(const Assembly&) = delete;

    // --- Boots ---

    static StartInfo fresh() { return StartInfo{}; }
    static StartInfo resetInfo(ResetReason r = ResetReason::Brownout) {
        StartInfo i;
        i.kind = StartKind::ColdOrReset;
        i.resetReason = r;
        return i;
    }
    static StartInfo deepSleepWake() {
        StartInfo i;
        i.kind = StartKind::DeepSleepWake;
        return i;
    }

    // --- Running the loop ---

    // Runs the loop until it plans a sleep, or until it would wait past
    // `forUs` from now -- then the clock stands at that horizon and nothing
    // is returned: the device is awake. run(0) delivers everything that needs
    // no time to pass. Without a horizon, an awake loop with nothing to wait
    // for is a failure (the board would hang there).
    std::optional<SleepPlan> run(std::optional<uint64_t> forUs) {
        EXPECT_FALSE(opts_.threaded) << "the threaded rig does not move time";
        const std::optional<uint64_t> stopAt =
            forUs ? std::optional<uint64_t>(w.clock.now + *forUs) : std::nullopt;
        int waits = 0;
        fakeWake.onWait = [&] {
            if (++waits > 100'000)
            {
                ADD_FAILURE() << "the loop spins: 100000 waits in one run";
                throw StopRun{};
            }
            battery.serviceTask();          // The services' tasks run while the loop waits.
            if (ports.anyNonEmpty())
                return;
            std::optional<uint64_t> next = fakeWake.waits.back();
            if (alarm.armedAt && (!next || *alarm.armedAt < *next))
            {
                next = alarm.armedAt;
            }
            if (!next || (stopAt && *next > *stopAt))
            {
                if (!stopAt)
                {
                    ADD_FAILURE() << "awake with nothing to wait for";
                }
                else if (*stopAt > w.clock.now)
                {
                    w.clock.now = *stopAt;
                }
                throw StopRun{};
            }
            if (*next > w.clock.now)
            {
                w.clock.now = *next;
            }
            if (alarm.armedAt && *alarm.armedAt <= w.clock.now)
            {
                alarm.armedAt.reset();
                ts.onAlarm();               // The esp_timer task.
            }
        };
        std::optional<SleepPlan> plan;
        try {
            plan = loop.runUntilSleep();
        } catch (const StopRun&) {
        } catch (const PowerCut&) {
            powerCut = true;
        }
        fakeWake.onWait = nullptr;
        return plan;
    }
    std::optional<SleepPlan> settle() { return run(0); }
    std::optional<SleepPlan> advance(uint64_t seconds) { return run(seconds * kAsmSec); }

    // --- Sources: each event goes into its own port ---

    void post(const Event& e) {
        switch (e.type()) {
            case EventType::BindingComplete:      binding.post(e); return;
            case EventType::MotionStarted:
            case EventType::MotionStopped:        motion.post(e); return;
            case EventType::MovementAllowed:
            case EventType::MovementUnverifiable: key.post(e); return;
            case EventType::TamperA:              tamperA.post(e); return;
            case EventType::TamperB:              tamperB.post(e); return;
            case EventType::BatteryLow:           batteryLow.post(e); return;
            case EventType::BatteryReserve:       batteryReserve.post(e); return;
            case EventType::BatteryRecovered:     batteryRecovered.post(e); return;
            case EventType::OtaFinished:          otaPort.post(e); return;
            case EventType::CmdStolen:
            case EventType::CmdCloseIncident:
            case EventType::CmdSetConfig:
            case EventType::CmdOta:
            case EventType::CmdPing:              commands.post(e); return;
            case EventType::ExternalPowerConnected:
            case EventType::ExternalPowerDisconnected: externalPower.post(e); return;
            case EventType::Timer:
                ADD_FAILURE() << "timer events come from the timer service, not from a test";
                return;
            case EventType::FaultRecorded:
                ADD_FAILURE() << "faults come from the fault record: use recordFault()";
                return;
        }
    }
    // A service records a fault, as on the board: the record, the flag of
    // the fault port, the doorbell.
    void recordFault(FaultKind kind, uint16_t detail) {
        recorder.record(kind, detail);
    }
    // A command with the next number, as the command processor sends it.
    CmdSeq command(EventType type) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        post(Event::createCommand(type, seq));
        return seq;
    }
    // A machine timer comes due now, as if armed for 0 (the forced-arm pass):
    // only if it is armed -- a timer not armed in this position never fires.
    bool makeDue(TimerType t) {
        if (!ts.isArmed(t))
            return false;
        ts.arm(t, 0);
        return true;
    }

    // --- Reaching the pairs of spec 5.2, section 4.1, through the ports ---

    void toGuard() {
        post(Event::createBindingComplete());
        settle();
    }
    void toCheckMoving() {
        toGuard();
        post(Event::createMotionStarted());
        settle();
    }
    void toCheckStopped() {   // Moved 25 s, longer than consistentMovementS.
        toCheckMoving();
        advance(25);
        post(Event::createMotionStopped());
        settle();
    }
    void toTripMoving() {
        toCheckMoving();
        auth.answerFound();
        settle();
    }
    void toTripStopped() {
        toTripMoving();
        post(Event::createMotionStopped());
        settle();
    }
    void toIncidentMoving() {   // No key within the limit.
        toCheckMoving();
        advance(config.config.keyCheckLimitUs / kAsmSec);
    }
    void toIncidentStopped() {
        toIncidentMoving();
        post(Event::createMotionStopped());
        settle();
    }
    void toIncidentStopped1Min() {
        toIncidentStopped();
        ASSERT_TRUE(ts.isArmed(TimerType::Still));
        while (sm.movement() != Movement::Stopped1Min && ts.isArmed(TimerType::Still))
        {
            advance(10);
        }
    }
    void toService() {
        toGuard();
        command(EventType::CmdOta);
        settle();
    }

    // A ride until `untilUs`: the device stays awake, and every key check
    // finds the owner's token. A sleep planned on the way, or time standing
    // still, fails the ride at once -- otherwise the caller's wait for the
    // clock would spin for ever. The caller checks HasFatalFailure().
    void rideWithTheOwnersKey(uint64_t untilUs)
    {
        while (w.clock.now < untilUs)
        {
            const uint64_t before = w.clock.now;
            ASSERT_FALSE(advance(60).has_value()) << "a sleep planned in a ride";
            ASSERT_GT(w.clock.now, before) << "time stood still";
            if (sm.state() == State::Check)
            {
                auth.answerFound();
                ASSERT_FALSE(settle().has_value()) << "a sleep planned in a ride";
            }
            ASSERT_EQ(sm.state(), State::Trip) << "the owner's key was not found";
        }
    }

    // --- Checks ---

    bool powerCut = false;  // A hook cut the power during the last run().

    uint32_t count(Counter c) const { return w.diagnostics[c]; }
    int countOf(MessageType t) const { return w.outbox.countOf(t); }
    void expectPosition(State s, Movement m) const {
        EXPECT_EQ(std::string(stateName(sm.state())), stateName(s));
        EXPECT_EQ(std::string(movementName(sm.movement())), movementName(m));
    }
    // After run(0): nothing due is left behind -- every armed machine timer
    // lies in the future (H2, J2: whatever came due was laid out and taken).
    void expectNothingDueLeft() const {
        for (size_t i = 0; i < kTimerTypeCount; ++i)
        {
            const auto t = static_cast<TimerType>(i);
            EXPECT_FALSE(tport.contains(t)) << timerName(t) << " left in the port";
        }
        EXPECT_FALSE(ports.anyNonEmpty()) << "an event left in a port";
        if (const auto d = ts.nextDeadline())
        {
            EXPECT_GT(*d, w.clock.now) << "a deadline due and not taken";
        }
    }

private:
    struct StopRun {};

public:
    World&  w;

private:
    Options opts_;

    // Single-threaded and threaded stand-ins; the references pick one.
    FakeGateSync       fakeGate_;
    HostGateSync       hostGate_;
    FakeTaskIdentity   fakeTasks_;
    ThreadTaskIdentity threadTasks_;
    IGateSync&         gateSync_;
    ITaskIdentity&     tasks_;

public:
    FakeWakeSignal fakeWake;
    HostWakeSignal hostWake{std::chrono::milliseconds(5000)};

private:
    IWakeSignal& wake_;

public:
    FakeLog          log;
    FakeFaultSink    faults;
    HostLock         regLock;   // Before the registry that uses it (P6).
    ActivityRegistry reg{faults, faults, regLock};
    SleepGate        gate{gateSync_, tasks_};
    ActivityDeps     deps{reg, gate, wake_, w.clock};

    // The timer service and its port.
    HostLock     tsLock;
    FakeAlarm    alarm;
    FakePortLock tportLock;
    TypeSetPort  tport{tportLock};
    TimerService ts{TimerServiceDeps{w.rtc, tsLock, alarm, tport, wake_, w.clock, faults, faults, tasks_}};

    // The ports, in the order of the port table (event loop spec 6.3, 9.1):
    // the round-robin walk follows it.
    FakePortLock portLocks[11];
    CircularEventPort<1, PortKind::Message> binding{portLocks[0], wake_, faults, {EventType::BindingComplete}};
    CircularEventPort<2, PortKind::State>   motion{portLocks[1], wake_, faults,
                                                   {EventType::MotionStarted, EventType::MotionStopped}};
    KeyPort key{portLocks[2], wake_, faults, {EventType::MovementAllowed, EventType::MovementUnverifiable}};
    CircularEventPort<1, PortKind::State>   tamperA{portLocks[3], wake_, faults, {EventType::TamperA}};
    CircularEventPort<1, PortKind::State>   tamperB{portLocks[4], wake_, faults, {EventType::TamperB}};
    CircularEventPort<1, PortKind::State>   batteryLow{portLocks[5], wake_, faults, {EventType::BatteryLow}};
    CircularEventPort<1, PortKind::State>   batteryReserve{portLocks[6], wake_, faults, {EventType::BatteryReserve}};
    CircularEventPort<1, PortKind::State>   batteryRecovered{portLocks[7], wake_, faults,
                                                             {EventType::BatteryRecovered}};
    CircularEventPort<1, PortKind::State>   externalPower{portLocks[8], wake_, faults,
                                                          {EventType::ExternalPowerConnected,
                                                           EventType::ExternalPowerDisconnected}};
    CircularEventPort<1, PortKind::Message> otaPort{portLocks[9], wake_, faults, {EventType::OtaFinished}};
    CircularEventPort<1, PortKind::Message> commands{portLocks[10], wake_, faults,
                                                     {EventType::CmdStolen, EventType::CmdCloseIncident,
                                                      EventType::CmdSetConfig, EventType::CmdOta,
                                                      EventType::CmdPing}};
    TimerEventPort timerPort{tport};
    TimerPortTap   timerTap{timerPort};

    // The fault record (the real one, over the World's RTC-no-init memory)
    // and its flag port, last in the walk.
    HostCriticalSection faultCs;
    FakeRandomSource    faultRandom;
    FaultRecorder       recorder{w.faultRecord, w.faultCrumb, faultCs, wake_, w.faultLives, faultRandom};
    FaultFlagPort       faultPort{recorder};
    PortSet             ports;

    // The services behind the machine.
    HostLock          authLock;
    KeySearchService  auth{deps, authLock, key, w.journal};
    HostLock          batteryLock;
    BatteryService    battery{deps, batteryLock, ts};
    FakeMotionSensor  sensor{w.journal};
    FakeTamperMonitor tamper{w.journal};
    FakePositioning   positioning{w.journal};
    FakeCommandReply  reply{w.journal};
    FakeOta           ota{w.journal};
    FakeConfigStore   config{w.journal};
    FakePowerStatus   power;
    AssemblyPolicy    policy;

    Services services{w.clock, log, ts, w.nvs, w.retained, w.outbox, sensor, auth, tamper,
                      positioning, reply, ota, config, power, w.diagnostics, policy, recorder};
    StateMachine sm{services};

    // The loop around it.
    FakeExternalPower   external;
    ForcedSleepState    forcedState{w.forcedSleep};
    ForcedSleepPlanner  forced{sm, external, reg, forcedState};
    RegularSleepPlanner regular{ports, reg, sm, external, ts};
    FakeWatchdog        watchdog;
    FakeBreadcrumb      crumb;
    FakeRadioPower      radio;
    EventLoop loop{EventLoopDeps{wake_, ports, ts, sm, reg, forced, regular, w.clock, watchdog, crumb,
                                 faults, radio, forcedState}};
    LastSleepCheck last{gate, reg, ports, ts, w.clock};
};

} // namespace ubisum
