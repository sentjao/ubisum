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
// rig the wait moves the clock to the moment the loop asked for -- the
// earliest of the planners' checks and the next timer to lay out -- what the
// board's wait does. run() stops at a horizon: the loop is still awake then,
// and the test looks at it. Stopping is a C++ exception thrown from the wait
// and caught in run(): the loop is between passes there, so nothing is half
// done. (Tests only; the core does not use exceptions.)
//
// The threaded rig (Options::threaded) uses the host's real doorbell, gate and
// task identity, so a service can run an operation on its own thread while the
// loop waits for it. It does not move time.

#include "CallJournal.h"
#include "CommandEvent.h"
#include "CommandFakes.h"
#include "FakeServices.h"
#include "LoopFakes.h"
#include "core/StateMachine.h"
#include "core/assembly/CoreAssembly.h"
#include "core/assembly/CoreInfrastructure.h"
#include "core/assembly/ICoreTrace.h"
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <functional>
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
    // NVS: the crash counter. And the chip's account of the next start.
    FakeCrashCounterStore crashCounter;
    FakeChipStartReasons  chip;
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

// Thrown by a test hook (e.g. FakeBreadcrumb::onBegin) to cut the power at
// that moment; run() catches it and the life is over: the test boots the next
// one on the same World after World::loseRtc().
struct PowerCut {};

// The machine's view of the timer service, with a count of the timer notices
// the machine handled, per type: how often it saw each timer. The machine asks
// consume() once for every timer notice it is handed, so the count is the
// count of notices the loop delivered.
class TimerConsumeTap : public IMachineTimers {
public:
    explicit TimerConsumeTap(IMachineTimers& inner) : inner_(inner) {}
    std::array<int, kTimerTypeCount> taken{};
    void arm(TimerType t, uint64_t delayUs) override { inner_.arm(t, delayUs); }
    void cancel(TimerType t) override { inner_.cancel(t); }
    void cancelAll() override { inner_.cancelAll(); }
    bool isArmed(TimerType t) const override { return inner_.isArmed(t); }
    bool consume(TimerType t) override {
        ++taken[timerIndex(t)];
        return inner_.consume(t);
    }
    int operator[](TimerType t) const { return taken[timerIndex(t)]; }

private:
    IMachineTimers& inner_;
};

// The core's trace, laid onto the fakes the tests look at: the faults the core
// recorded into `faults` (kept there, not passed on again: the fault record
// already has them), each handled event into `crumb` and its hooks.
class RigTrace : public ICoreTrace {
public:
    RigTrace(FakeFaultSink& faults, FakeBreadcrumb& crumb) : faults_(faults), crumb_(crumb) {}
    void faultRecorded(FaultKind kind, uint16_t detail) override { faults_.keep(kind, detail); }
    void handling(EventType t, State s, Movement m, PowerMode p) override { crumb_.beginHandling(t, s, m, p); }

private:
    FakeFaultSink&  faults_;
    FakeBreadcrumb& crumb_;
};

// The fault record and the breadcrumb of the World, as they stood when a life
// ended. Restored after every member of the life is gone: the sources leaving
// the registry report that they were destroyed after the loop started, which
// on the board never happens (they are static). That report is an artefact of
// the rig and must not reach the next life.
class EndOfLifeRecord {
public:
    explicit EndOfLifeRecord(World& w) : w_(w) {}
    void capture() {
        record_ = w_.faultRecord;
        crumb_ = w_.faultCrumb;
        captured_ = true;
    }
    ~EndOfLifeRecord() {
        if (!captured_)
            return;
        w_.faultRecord = record_;
        w_.faultCrumb = crumb_;
    }

private:
    World&          w_;
    FaultRecordData record_;
    Breadcrumb      crumb_;
    bool            captured_ = false;
};

// The key search service: an ActivitySource (A4) behind the machine's
// IMovementAuthorization. The machine orders a search; the test answers for
// the service, and the answer is posted inside one KeySearch operation, before
// its end, as the base class guarantees. Calls are journaled like
// FakeAuthorization's.
class KeySearchService : public ActivitySource, public IMovementAuthorization {
public:
    static constexpr uint64_t kLimitUs = 60 * kAsmSec;

    KeySearchService(const ActivityDeps& deps, IOpLock& lock, IKeySearchEvents& port, CallJournal& j)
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

    std::function<void()> onStarted;   // Optional: told when the service starts.

    // The service answers the current order.
    void answerFound(KeyKind kind = KeyKind::Token, KeyId keyId = 7) {
        const AuthOp op = order_;
        ASSERT_NE(op, 0u) << "no key search ordered";
        runOperation(OperationKind::KeySearch, kLimitUs,
                     [&](OpToken) { port_.movementAllowed(op, kind, keyId); });
        order_ = 0;
    }
    void answerUnverifiable() {
        const AuthOp op = order_;
        ASSERT_NE(op, 0u) << "no key search ordered";
        runOperation(OperationKind::KeySearch, kLimitUs,
                     [&](OpToken) { port_.movementUnverifiable(op); });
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
    void onStart() override {
        if (onStarted)
        {
            onStarted();
        }
    }

private:
    IKeySearchEvents& port_;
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
    bool armOnStart = false;  // The reset path: the service arms its job when it starts.
    bool order = false;  // The order bit (spec 5.8 p. 8).
    int  measurements = 0;
    std::function<void()> onStarted;   // Optional: told when the service starts.
    std::function<void()> onDue;       // Optional: told when its job comes due.

    void onServiceTimerDue(ServiceTimer) override {
        order = true;
        if (onDue)
        {
            onDue();
        }
    }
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
    void onStart() override {
        if (onStarted)
        {
            onStarted();
        }
        if (armOnStart && periodUs)
        {
            timers_.arm(ServiceTimer::BatteryCheck, *periodUs);
        }
    }

private:
    IServiceTimers& timers_;
};

// The configuration store as the board wires it: one object takes SET_CONFIG's
// data from the command processor and answers the machine's cell. A trial
// succeeds only for data kept under the same command number.
class ConfigService : public FakeConfigStore, public IConfigIntake {
public:
    using FakeConfigStore::FakeConfigStore;

    struct Kept {
        CmdSeq               seq;
        std::vector<uint8_t> config;
        ConfigHash           hash;
    };
    std::optional<Kept>   kept;       // The one slot: the last data handed over.
    std::vector<Kept>     accepted;   // Every call.
    std::function<void()> onAccept;   // Optional: told on every call.

    void accept(CmdSeq seq, std::span<const uint8_t> bytes, const ConfigHash& hash) override
    {
        kept = Kept{seq, std::vector<uint8_t>(bytes.begin(), bytes.end()), hash};
        accepted.push_back(*kept);
        if (onAccept)
        {
            onAccept();
        }
    }
    bool applyTrial(CmdSeq seq) override
    {
        const bool settled = FakeConfigStore::applyTrial(seq);
        return settled && kept && kept->seq == seq;
    }
};

// The update service as the board wires it: one object takes OTA's data from
// the command processor and answers the machine's cell with the limit kept
// under the command's number -- 0, an invalid limit, when there is none.
class UpdateService : public FakeOta, public IOtaIntake {
public:
    using FakeOta::FakeOta;

    struct Kept {
        CmdSeq      seq;
        uint64_t    limitUs;
        std::string imagePath;
    };
    std::optional<Kept>   kept;       // The one slot: the last data handed over.
    std::vector<Kept>     accepted;   // Every call.
    bool                  draining = false;
    std::function<void()> onAccept;   // Optional: told on every call.
    mutable std::vector<CmdSeq> limitLookups;   // Every updateLimitUs() call.

    uint64_t updateLimitUs(CmdSeq seq) const override
    {
        limitLookups.push_back(seq);
        if (!kept || kept->seq != seq)
            return 0;
        return kept->limitUs;
    }
    void accept(CmdSeq seq, uint64_t commandLimitUs, std::string_view imagePath) override
    {
        kept = Kept{seq, commandLimitUs, std::string(imagePath)};
        accepted.push_back(*kept);
        if (onAccept)
        {
            onAccept();
        }
    }
    bool isDrainingBeforeReboot() const override { return draining; }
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

    // Boots through the core's own start order (CoreAssembly::start). Before
    // a reset boot the test calls World::loseRtc(): RTC memory does not
    // survive it. `info` is told to the chip as the chip would tell it: the
    // core reads the start's facts itself. A start that ends in safe mode
    // leaves its plan in startPlan.
    Assembly(World& w, StartInfo info, Options o) : w(w), opts_(o),
        gateSync_(o.threaded ? static_cast<IGateSync&>(hostGate_) : fakeGate_),
        tasks_(o.threaded ? static_cast<ITaskIdentity&>(threadTasks_) : fakeTasks_),
        wake_(o.threaded ? static_cast<IWakeSignal&>(hostWake) : fakeWake)
    {
        // A fault a test records through `faults` reaches the real record, as
        // a fault of the core would.
        faults.forwardTo = &recorder;
        faults.forwardHealthTo = &recorder;
        policy.heartbeatUs = o.heartbeatUs;
        external.external = o.externalPower;
        battery.periodUs = o.batteryPeriodUs;
        battery.armOnStart = info.kind == StartKind::ColdOrReset && o.armBatteryOnReset;

        ts.bindOwner(ServiceTimer::BatteryCheck, battery, battery);

        // The steps of the start, in the order they happened. The hooks on
        // the World's fakes are taken off again: the World outlives this life.
        w.faultLives.onTake = [this] { startSteps.emplace_back("fault record: new life"); };
        battery.onStarted = [this] { startSteps.emplace_back("battery service started"); };
        auth.onStarted = [this] { startSteps.emplace_back("key search started"); };
        battery.onDue = [this] { startSteps.emplace_back("battery job handed over"); };
        w.nvs.onLoad = [this] { startSteps.emplace_back("machine started from the snapshot"); };
        w.chip.onRead = [this] { startSteps.emplace_back("start facts read"); };
        w.crashCounter.onLoad = [this] { startSteps.emplace_back("crash counter read"); };
        tellTheChip(info);
        startPlan = core.start();
        w.chip.onRead = nullptr;
        w.crashCounter.onLoad = nullptr;
        w.faultLives.onTake = nullptr;
        w.nvs.onLoad = nullptr;
        battery.onStarted = nullptr;
        auth.onStarted = nullptr;
        battery.onDue = nullptr;
    }

    // The end of a life in the rig is the destruction of this object; on the
    // board the chip just sleeps or resets and nothing is destroyed. The
    // destructor body runs before the members are destroyed.
    ~Assembly()
    {
        faults.forwardTo = nullptr;
        faults.forwardHealthTo = nullptr;
        endOfLife_.capture();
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

    std::optional<SleepPlan> startPlan;   // Set: the start ended in safe mode.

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
            if (fakeWake.takeRing())
                return;                     // Rung during the wait: the loop recomputes it, no time passes.
            const std::optional<uint64_t> next = fakeWake.waits.back();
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
        };
        // A loop that never waits -- an event that comes back as soon as it
        // is taken -- spins without a wait; it fails the run too.
        const auto testHook = crumb.onBegin;
        int handled = 0;
        crumb.onBegin = [&](EventType t, State st, Movement m, PowerMode pm) {
            if (++handled > 100'000)
            {
                ADD_FAILURE() << "the loop spins: 100000 events in one run";
                throw StopRun{};
            }
            if (testHook)
            {
                testHook(t, st, m, pm);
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
        crumb.onBegin = testHook;
        return plan;
    }
    std::optional<SleepPlan> settle() { return run(0); }
    std::optional<SleepPlan> advance(uint64_t seconds) { return run(seconds * kAsmSec); }

    // --- Sources: each event goes into its own port ---

    // A test's event, put through its source's narrow port, as the source
    // would put it.
    void post(const Event& e)
    {
        switch (e.type()) {
            case EventType::BindingComplete:           bindingPort.bindingComplete(); return;
            case EventType::MotionStarted:             motionPort.motionStarted(); return;
            case EventType::MotionStopped:             motionPort.motionStopped(); return;
            case EventType::MovementAllowed:
                keyPort.movementAllowed(e.auth().op, e.auth().kind, e.auth().keyId);
                return;
            case EventType::MovementUnverifiable:      keyPort.movementUnverifiable(e.authOp()); return;
            case EventType::TamperA:                   tamperPort.tamperA(); return;
            case EventType::TamperB:                   tamperPort.tamperB(); return;
            case EventType::BatteryReserve:            powerPort.batteryReserve(); return;
            case EventType::BatteryRecovered:          powerPort.batteryRecovered(); return;
            case EventType::OtaFinished:               otaPort.otaFinished(e.ota()); return;
            case EventType::CmdStolen:
            case EventType::CmdCloseIncident:
            case EventType::CmdSetConfig:
            case EventType::CmdOta:
            case EventType::CmdCloseStolen:
            case EventType::CmdRefused:                sendCommand(e); return;
            case EventType::ExternalPowerConnected:    powerPort.externalPowerConnected(); return;
            case EventType::ExternalPowerDisconnected: powerPort.externalPowerDisconnected(); return;
            case EventType::Timer:
                ADD_FAILURE() << "timer events come from the timer service, not from a test";
                return;
            case EventType::FaultRecorded:
                ADD_FAILURE() << "faults come from the fault record: use recordFault()";
                return;
        }
    }
    // A command as the server sends it: a reply with this one command lies in
    // the receive buffer, and the transport rings the loop. The loop's pass
    // hands it to the command processor once that is idle.
    void sendCommand(const Event& e)
    {
        delivery.waiting.push_back({ReplyCommand{e.cmdSeq(), decodedFrom(e, ota.limitUs)}});
        wake_.ring();
    }
    // A service records a fault, as on the board: the record, the flag of
    // the fault port, the doorbell.
    void recordFault(FaultKind kind, uint16_t detail) {
        recorder.record(kind, detail);
    }
    // A command with the next number, as the server sends it.
    CmdSeq command(EventType type) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        post(commandEvent(type, seq, sm.fields().incidentId));
        return seq;
    }
    // A close command for the given incident number.
    CmdSeq closeIncident(IncidentId incident) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        post(Event::createCloseIncident(seq, incident));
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

    // The chip's view of a start the test names. A forced sleep is a wake
    // from deep sleep with the mark set; an OTA reboot, a software restart
    // into an image waiting to be confirmed.
    void tellTheChip(const StartInfo& info) {
        w.chip.wake = 0;
        w.chip.pendingVerify = false;
        if (info.kind == StartKind::DeepSleepWake)
        {
            w.chip.reason = ResetReason::DeepSleepWake;
            w.chip.wake = static_cast<uint32_t>(WakeReason::Timer);
            return;
        }
        if (info.resetReason == ResetReason::ForcedSleep)
        {
            w.chip.reason = ResetReason::DeepSleepWake;
            w.chip.wake = static_cast<uint32_t>(WakeReason::Timer);
            w.forcedSleep.mark = true;
            return;
        }
        if (info.resetReason == ResetReason::OtaReboot)
        {
            w.chip.reason = ResetReason::Software;
            w.chip.pendingVerify = true;
            return;
        }
        w.chip.reason = info.resetReason;
    }

public:
    World&  w;

private:
    Options opts_;
    EndOfLifeRecord endOfLife_{w};   // Destroyed last: after every member of the life.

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
    std::vector<std::string> startSteps;   // What the start did, in order (see the constructor).
    FakeLog          log;
    FakeFaultSink    faults;
    FakeBreadcrumb   crumb;
    RigTrace         trace{faults, crumb};

    // The platform's locks: one per guarded thing.
    HostLock            regLock;
    HostLock            tsLock;
    FakePortLock        tportLock;
    FakePortLock        portLocks[8];
    HostCriticalSection faultCs;
    FakeRandomSource    faultRandom;

    // The lower layer of the core, over the World's memory.
    CoreInfrastructure infra{
        CorePlatform{w.clock, wake_, gateSync_, tasks_, w.faultLives, faultRandom, w.chip, w.crashCounter, trace},
        CoreMemory{w.rtc, w.forcedSleep, w.faultRecord, w.faultCrumb},
        CoreLocks{regLock, tsLock, tportLock, portLocks[0], portLocks[1], portLocks[2], portLocks[3],
                  portLocks[4], portLocks[5], portLocks[6], portLocks[7], faultCs}};
    ActivityRegistry&   reg = infra.registry();
    SleepGate&          gate = infra.gate();
    const ActivityDeps& deps = infra.activityDeps();
    TimerService&       ts = infra.timers();
    TypeSetPort&        tport = infra.timerPort();
    BindingPort&        bindingPort = infra.bindingPort();
    MotionPort&         motionPort = infra.motionPort();
    KeySearchPort&      keyPort = infra.keySearchPort();
    TamperPort&         tamperPort = infra.tamperPort();
    PowerPort&          powerPort = infra.powerPort();
    OtaPort&            otaPort = infra.otaPort();
    FaultEventPort&     faultPort = infra.faultPort();
    FaultRecorder&      recorder = infra.faultRecord();

    // The services, built on the lower layer.
    HostLock          authLock;
    KeySearchService  auth{deps, authLock, keyPort, w.journal};
    HostLock          batteryLock;
    BatteryService    battery{deps, batteryLock, ts};
    FakeMotionSensor  sensor{w.journal};
    FakeTamperMonitor tamper{w.journal};
    FakePositioning   positioning{w.journal};
    FakeCommandReply  reply{w.journal};
    UpdateService     ota{w.journal};      // Its limitUs is what the server's OTA carries.
    ConfigService     config{w.journal};
    FakePowerStatus   power;
    AssemblyPolicy    policy;
    TimerConsumeTap   timerTap{ts};

    Services services{w.clock, log, timerTap, w.nvs, w.retained, w.outbox, sensor, auth, tamper,
                      positioning, reply, ota, config, power, w.diagnostics, policy, recorder,
                      infra.faultSink()};

    // The upper layer of the core: the machine and the loop around it. The
    // server's replies wait in `delivery`; SET_CONFIG's and OTA's data go to
    // the same configuration store and update service the machine asks.
    FakeExternalPower     external;
    FakeWatchdog          watchdog;
    FakeRadioPower        radio;
    ScriptedReplyDelivery delivery;
    std::array<ActivitySource*, 2> startOrder{&battery, &auth};
    CoreAssembly core{infra, services, LoopSeams{external, watchdog, radio, delivery, config, ota}, startOrder};
    StateMachine&        sm = core.machine();
    ForcedSleepState&    forcedState = core.forcedSleepState();
    ForcedSleepPlanner&  forced = core.forcedPlanner();
    RegularSleepPlanner& regular = core.regularPlanner();
    EventLoop&           loop = core.loop();
    LastSleepCheck&      last = core.lastSleepCheck();
    PortSet&             ports = core.loopPorts().ports();
    CommandProcessor&    processor = core.loopPorts().commands();
};

} // namespace ubisum
