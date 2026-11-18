#pragma once
// Host-side fakes for the event-loop core (event loop spec section 15). Each
// fake is a hand-written stand-in for a platform seam; where ordering matters,
// several fakes append to one shared log so a test can assert the sequence.
//
// Two kinds: plain fakes that record calls for single-threaded tests, and
// "Host*" stand-ins with real synchronisation (std::mutex, condition variable)
// for the multi-threaded tests -- they behave like the board's primitives.
#include "core/Event.h"
#include "core/IClock.h"
#include "core/loop/ActivityRegistry.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IChipStartReasons.h"
#include "core/loop/ICrashCounterStore.h"
#include "core/loop/IExternalPower.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"
#include "core/loop/IGateSync.h"
#include "core/loop/ILock.h"
#include "core/loop/IMachine.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IPorts.h"
#include "core/loop/IRadioPower.h"
#include "core/loop/IRandomSource.h"
#include "core/loop/IRecordLifeCounter.h"
#include "core/loop/ISleepPlanner.h"
#include "core/loop/ITaskIdentity.h"
#include "core/loop/ITimerSchedule.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/IWatchdog.h"
#include "core/loop/SleepGate.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ubisum {

using Log = std::vector<std::string>;

// --- clock -----------------------------------------------------------------

// The loop's clock: atomic, for the multi-threaded tests. Not named FakeClock:
// FakeServices.h has the machine's FakeClock, and a test of the whole
// assembly includes both headers.
class FakeLoopClock : public IClock {
public:
    std::atomic<uint64_t> now{0};
    // Optional: called after each read with the read's number (1, 2, ...), so a
    // test can move time BETWEEN two reads inside one call (P1, P3). The value
    // returned is the one before the hook ran.
    std::function<void(int)> afterRead;
    mutable std::atomic<int> reads{0};
    uint64_t nowMonotonicUs() const override
    {
        const uint64_t t = now.load();
        const int n = ++reads;
        if (afterRead)
        {
            afterRead(n);
        }
        return t;
    }
};

// --- doorbell --------------------------------------------------------------

// Single-threaded: counts rings, records each wait's moment, never blocks.
// A ring is latched like on the board: a ring before a wait ends that wait at
// once, and a ring raised inside onWait (a service task arming its job) can be
// taken by the driver, so it does not move time past a deadline it never saw.
class FakeWakeSignal : public IWakeSignal {
public:
    explicit FakeWakeSignal(Log* log = nullptr) : log_(log) {}
    std::atomic<int> ringCount{0};
    std::vector<std::optional<uint64_t>> waits;
    std::function<void()> onWait;   // runs inside waitUntil (e.g. advance the clock)
    void ring() override
    {
        ++ringCount;
        rung_ = true;
        if (log_)
        {
            log_->push_back("ring");
        }
    }
    void waitUntil(std::optional<uint64_t> wakeByUs) override
    {
        waits.push_back(wakeByUs);
        if (takeRing())
            return;   // A ring before the wait: the wait ends at once, no time passes.
        if (onWait)
        {
            onWait();
        }
        takeRing();   // A ring inside the wait has ended it; the next wait starts clean.
    }
    // True once per latched ring.
    bool takeRing()
    {
        const bool rung = rung_;
        rung_ = false;
        return rung;
    }
private:
    Log* log_;
    bool rung_ = false;
};

// Multi-threaded: a latch flag + condition variable, the predicate checked
// under the mutex (without it: the lost-wake-up race, spec 5.1). The deadline
// is ignored except as a bounded wait, so a test never hangs.
class HostWakeSignal : public IWakeSignal {
public:
    // The bounded wait keeps a broken test from hanging forever. A test that
    // checks a ring was NOT lost passes a long bound and reads wokeByRing: a
    // short bound would hide a lost ring (review-3).
    explicit HostWakeSignal(std::chrono::milliseconds bound = std::chrono::milliseconds(200))
        : bound_(bound)
    {
    }
    void ring() override {
        { std::lock_guard<std::mutex> g(m_); rung_ = true; }
        cv_.notify_one();
    }
    void waitUntil(std::optional<uint64_t>) override {
        std::unique_lock<std::mutex> g(m_);
        waiting = true;
        wokeByRing = cv_.wait_for(g, bound_, [&] { return rung_; });
        waiting = false;
        rung_ = false;  // Taken by this same call (rule 2).
    }
    std::atomic<bool> waiting{false};
    std::atomic<bool> wokeByRing{false};
private:
    std::chrono::milliseconds bound_;
    std::mutex m_;
    std::condition_variable cv_;
    bool rung_ = false;
};

// --- locks ----------------------------------------------------------------

class FakePortLock : public IPortLock {
public:
    std::mutex m;
    void lock() override { m.lock(); }
    void unlock() override { m.unlock(); }
};

// A real mutex that also says whether it is held (for the J9 check).
class HostLock : public ILock {
public:
    std::mutex m;
    std::atomic<bool> held{false};
    void lock() override { m.lock(); held = true; }
    void unlock() override { held = false; m.unlock(); }
};

// A critical section with real exclusion, for tests where several threads
// record faults (the board's portENTER_CRITICAL is a real lock too).
class HostCriticalSection : public ICriticalSection {
public:
    void enter() override
    {
        m_.lock();
    }
    void exit() override
    {
        m_.unlock();
    }

private:
    std::mutex m_;
};

class FakeCriticalSection : public ICriticalSection {
public:
    int depth = 0, maxDepth = 0;
    void enter() override { ++depth; if (depth > maxDepth) maxDepth = depth; }
    void exit() override { --depth; }
};

// --- random source ---------------------------------------------------------

// A different number on every call, from a settable start (a Weyl sequence:
// the step is odd, so no number repeats for 2^32 calls).
class FakeRandomSource : public IRandomSource {
public:
    uint32_t next = 0x1234ABCDu;
    int calls = 0;
    uint32_t next32() override
    {
        ++calls;
        const uint32_t n = next;
        next += 0x9E3779B9u;
        return n;
    }
};

// --- fault record life counter ----------------------------------------------

// The NVS counter of the fault record's lives (decision 4.11): hands out
// next, next + 1, ...; broken = the store cannot be read (decision 4.13).
// insideSection, if set, says whether a critical section is open at the call:
// the board's counter writes flash, which must never happen inside one.
class FakeRecordLifeCounter : public IRecordLifeCounter {
public:
    uint32_t next = 1;
    bool broken = false;
    int calls = 0;
    std::function<bool()> insideSection;
    bool calledInsideSection = false;
    std::function<void()> onTake;   // Optional: told on every call.
    std::optional<uint32_t> takeNext() override
    {
        ++calls;
        if (onTake)
        {
            onTake();
        }
        if (insideSection && insideSection())
        {
            calledInsideSection = true;
        }
        if (broken)
            return std::nullopt;
        return next++;
    }
};

// --- task identity --------------------------------------------------------

// A settable "current task": single-threaded tests switch it by hand.
class FakeTaskIdentity : public ITaskIdentity {
public:
    std::atomic<TaskId> id{1};
    TaskId current() const override { return id.load(); }
};

// The real thread id: for multi-threaded tests.
class ThreadTaskIdentity : public ITaskIdentity {
public:
    TaskId current() const override {
        return static_cast<TaskId>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    }
};

// --- gate sync --------------------------------------------------------------

// The host half of the sleep gate: a mutex, and an "open" signal as a flag +
// condition variable (the board uses a FreeRTOS mutex and an event group).
class HostGateSync : public IGateSync {
public:
    void lock() override { m_.lock(); }
    void unlock() override { m_.unlock(); }
    void waitOpenSignal(uint64_t timeoutUs) override {
        ++waitCount;
        std::unique_lock<std::mutex> g(sm_);
        cv_.wait_for(g, std::chrono::microseconds(timeoutUs), [&] { return open_; });
    }
    void signalOpen() override {
        { std::lock_guard<std::mutex> g(sm_); open_ = true; }
        cv_.notify_all();
    }
    void clearOpenSignal() override {
        std::lock_guard<std::mutex> g(sm_);
        open_ = false;
    }
    std::atomic<int> waitCount{0};
private:
    std::mutex m_;
    std::mutex sm_;
    std::condition_variable cv_;
    bool open_ = false;
};

// Single-threaded gate sync: waitOpenSignal returns at once (a "timeout") and
// runs a hook, so a test can play out "wait, time out, re-check, wait again".
class FakeGateSync : public IGateSync {
public:
    int locks = 0, waits = 0, signals = 0, clears = 0;
    std::vector<uint64_t> waitTimeouts;
    std::function<void()> onWait;
    void lock() override { ++locks; }
    void unlock() override {}
    void waitOpenSignal(uint64_t timeoutUs) override {
        ++waits;
        waitTimeouts.push_back(timeoutUs);
        if (onWait) onWait();
    }
    void signalOpen() override { ++signals; }
    void clearOpenSignal() override { ++clears; }
};

// --- machine --------------------------------------------------------------

class FakeMachine : public IMachine {
public:
    explicit FakeMachine(Log* log = nullptr) : log_(log) {}
    State     st = State::Guard;
    Movement  mv = Movement::Stopped;
    PowerMode pw = PowerMode::Normal;
    std::vector<EventType> handled;
    std::function<void(const Event&)> onHandle;
    int persistCount = 0;

    void handle(const Event& e) override {
        handled.push_back(e.type());
        if (log_) log_->push_back("handle");
        if (onHandle) onHandle(e);
    }
    State     state() const override { return st; }
    Movement  movement() const override { return mv; }
    PowerMode powerMode() const override { return pw; }
    void persistIfChanged() override { ++persistCount; if (log_) log_->push_back("persist"); }
private:
    Log* log_;
};

// --- ports ----------------------------------------------------------------

// The loop's view of the ports, scripted: events to hand out, a forced
// "non-empty" answer, and the receipts.
class FakePorts : public IPorts {
public:
    explicit FakePorts(Log* log = nullptr) : log_(log) {}
    std::deque<Event> items;
    bool forceNonEmpty = false;
    std::vector<EventType> deliveredEvents;
    int takeCount = 0;

    void preload(const Event& e) { items.push_back(e); }

    std::optional<Event> takeNext() override {
        ++takeCount;
        if (items.empty()) return std::nullopt;
        Event e = items.front();
        items.pop_front();
        if (log_) log_->push_back("take");
        return e;
    }
    bool anyNonEmpty() const override { return forceNonEmpty || !items.empty(); }
    void delivered(const Event& e) override {
        deliveredEvents.push_back(e.type());
        if (log_) log_->push_back("delivered");
    }
private:
    Log* log_;
};

// A scripted single port for the PortSet tests.
class FakeEventPort : public IEventPort {
public:
    explicit FakeEventPort(EventType owned) : owned_(owned) {}
    std::deque<Event> items;
    int deliveredCount = 0;
    std::optional<Event> take() override {
        if (items.empty()) return std::nullopt;
        Event e = items.front();
        items.pop_front();
        return e;
    }
    bool nonEmpty() const override { return !items.empty(); }
    bool owns(EventType t) const override { return t == owned_; }
    void delivered(const Event&) override { ++deliveredCount; }
private:
    EventType owned_;
};

// --- timer layout -----------------------------------------------------------

class FakeTimerLayout : public ITimerLayout {
public:
    explicit FakeTimerLayout(Log* log = nullptr) : log_(log) {}
    int calls = 0;
    std::function<void()> onLayout;
    std::optional<uint64_t> layoutDeadline;   // What nextLayoutDeadline() answers.
    std::optional<uint64_t> nextLayoutDeadline() const override
    {
        return layoutDeadline;
    }
    void layoutExpired() override
    {
        ++calls;
        if (log_)
        {
            log_->push_back("layout");
        }
        if (onLayout)
        {
            onLayout();
        }
    }
private:
    Log* log_;
};

// --- watchdog -------------------------------------------------------------

class FakeWatchdog : public IWatchdog {
public:
    explicit FakeWatchdog(Log* log = nullptr) : log_(log) {}
    int subscribeCount = 0, unsubscribeCount = 0, feedCount = 0;
    bool subscribed = false;
    void subscribe() override { ++subscribeCount; subscribed = true; }
    void unsubscribe() override { ++unsubscribeCount; subscribed = false; }
    void feed() override { ++feedCount; if (log_) log_->push_back("feed"); }
private:
    Log* log_;
};

// --- breadcrumb -----------------------------------------------------------

class FakeBreadcrumb : public IBreadcrumb {
public:
    explicit FakeBreadcrumb(Log* log = nullptr) : log_(log) {}
    int beginCount = 0, endCount = 0;
    uint16_t lastEventType = 0;
    uint8_t  lastState = 0, lastMovement = 0, lastPower = 0;
    // Optional: runs first, before the machine handles the event. A test may
    // throw from it to cut the power at exactly this moment (assembly tests).
    std::function<void(EventType, State, Movement, PowerMode)> onBegin;
    void beginHandling(EventType eventType, State state, Movement movement, PowerMode power) override {
        if (onBegin)
        {
            onBegin(eventType, state, movement, power);
        }
        ++beginCount;
        lastEventType = static_cast<uint16_t>(eventType);
        lastState = static_cast<uint8_t>(state);
        lastMovement = static_cast<uint8_t>(movement);
        lastPower = static_cast<uint8_t>(power);
        if (log_) log_->push_back("begin");
    }
    void endHandling() override { ++endCount; if (log_) log_->push_back("end"); }
private:
    Log* log_;
};

// --- fault sink -----------------------------------------------------------

// Keeps what was recorded, for the tests to look at. With forwardTo set it
// also passes everything on -- the assembly rig forwards to the real
// FaultRecorder, as app_main wires the loop to it (A2b review, M5).
class FakeFaultSink : public IFaultSink, public IHealthCounters {
public:
    struct Entry { FaultKind kind; uint16_t detail; };
    std::vector<Entry> records;
    mutable std::mutex m;
    uint64_t maxLateUs = 0;
    int      lateNotes = 0;
    IFaultSink*      forwardTo = nullptr;
    IHealthCounters* forwardHealthTo = nullptr;
    void noteGuardLateness(uint64_t lateUs) override
    {
        {
            std::lock_guard<std::mutex> g(m);
            ++lateNotes;
            if (lateUs > maxLateUs)
            {
                maxLateUs = lateUs;
            }
        }
        if (forwardHealthTo)
        {
            forwardHealthTo->noteGuardLateness(lateUs);
        }
    }
    void record(FaultKind kind, uint16_t detail) override {
        keep(kind, detail);
        if (forwardTo)
        {
            forwardTo->record(kind, detail);
        }
    }
    // Only keeps it: for a fault the real record already took.
    void keep(FaultKind kind, uint16_t detail) {
        std::lock_guard<std::mutex> g(m);
        records.push_back({kind, detail});
    }
    int count(FaultKind k) const {
        std::lock_guard<std::mutex> g(m);
        int n = 0; for (auto& e : records) if (e.kind == k) ++n; return n;
    }
    // The detail of the last fault of this kind; 0xFFFF when there is none.
    uint16_t lastDetail(FaultKind k) const {
        std::lock_guard<std::mutex> g(m);
        uint16_t d = 0xFFFF;
        for (auto& e : records)
        {
            if (e.kind == k)
            {
                d = e.detail;
            }
        }
        return d;
    }
    int countContract(ContractViolationKind violation) const {
        std::lock_guard<std::mutex> g(m);
        int n = 0;
        for (auto& e : records)
        {
            if (e.kind == FaultKind::ContractViolation && e.detail == static_cast<uint16_t>(violation))
            {
                ++n;
            }
        }
        return n;
    }
};

// --- radio power ----------------------------------------------------------

class FakeRadioPower : public IRadioPower {
public:
    explicit FakeRadioPower(Log* log = nullptr) : log_(log) {}
    int forceOffCount = 0;
    void forceOff() override { ++forceOffCount; if (log_) log_->push_back("forceOff"); }
private:
    Log* log_;
};

// --- start facts and the crash counter -----------------------------------

// The chip's account of a start, set by the test.
class FakeChipStartReasons : public IChipStartReasons {
public:
    ResetReason      reason = ResetReason::PowerOn;
    uint32_t         wake = 0;
    bool             pendingVerify = false;
    ImageFingerprint image = {0xA1, 0xB2, 0xC3, 0xD4, 0x01, 0x02, 0x03, 0x04};
    std::function<void()> onRead;   // Optional: told when the reset reason is read.

    ResetReason resetReason() const override
    {
        if (onRead)
        {
            onRead();
        }
        return reason;
    }
    uint32_t wakeReasons() const override { return wake; }
    bool imagePendingVerify() const override { return pendingVerify; }
    ImageFingerprint imageFingerprint() const override { return image; }
};

// The crash counter in NVS. The next `failWrites` writes fail; a set
// `loadError` makes every read fail.
class FakeCrashCounterStore : public ICrashCounterStore {
public:
    std::optional<CrashGuardData> stored;
    std::optional<int32_t>        loadError;
    int     failWrites = 0;
    int32_t writeError = 0x1105;
    int     loads = 0;
    int     saves = 0;   // Attempts, failed ones too.
    std::function<void()> onLoad;   // Optional: told on every read.

    CrashCounterLoad load() override
    {
        ++loads;
        if (onLoad)
        {
            onLoad();
        }
        if (loadError)
            return CrashCounterLoad::failed(*loadError);
        if (stored)
            return CrashCounterLoad::found(*stored);
        return CrashCounterLoad::absent();
    }
    int32_t save(const CrashGuardData& d) override
    {
        ++saves;
        if (failWrites > 0)
        {
            --failWrites;
            return writeError;
        }
        stored = d;
        return 0;
    }
};

// --- power status / timer schedule ---------------------------------------

class FakeExternalPower : public IExternalPower {
public:
    bool external = false;
    std::function<void()> onRead;   // runs before each read (e.g. unplug "between" reads)
    bool externalPower() const override {
        if (onRead) onRead();
        return external;
    }
};

class FakeTimerSchedule : public ITimerSchedule {
public:
    std::optional<uint64_t> next;
    std::function<void()> onRead;   // runs on each read (e.g. arm "late")
    std::optional<uint64_t> nextDeadline() const override {
        if (onRead) onRead();
        return next;
    }
};

// --- sleep planner --------------------------------------------------------

// A scriptable planner for the EventLoop mechanics tests: returns `result`
// and records how often it was asked. The real planners are tested on their
// own.
class FakeSleepPlanner : public ISleepPlanner {
public:
    std::optional<SleepPlan> result;               // returned once the script is empty
    std::deque<std::optional<SleepPlan>> script;   // one scripted answer per call, in order
    std::optional<uint64_t>  timeout;
    int planCount = 0, timeoutCount = 0;
    Log*        log = nullptr;   // Optional: each plan() call as "<name>.plan".
    std::string name;
    std::optional<SleepPlan> plan(uint64_t) override {
        ++planCount;
        if (log)
        {
            log->push_back(name + ".plan");
        }
        if (!script.empty()) { auto r = script.front(); script.pop_front(); return r; }
        return result;
    }
    std::optional<uint64_t> nextCheckTimeout(uint64_t) override { ++timeoutCount; return timeout; }
};

// --- activity sources -----------------------------------------------------

// Everything an ActivitySource needs, wired for single-threaded tests: a fake
// gate sync (never blocks), a fake doorbell, a manual clock, the loop task = 1.
struct ActivityRig {
    FakeFaultSink    faults;
    HostLock         regLock;        // created before the registry that uses it (P6)
    ActivityRegistry reg{faults, faults, regLock};
    FakeGateSync     gateSync;
    FakeTaskIdentity tasks;          // id 1 = the loop task (it builds the gate)
    SleepGate        gate{gateSync, tasks};
    FakeWakeSignal   wake;
    FakeLoopClock        clock;
    ActivityDeps     deps{reg, gate, wake, clock};
};

// A concrete ActivitySource for tests: runs a body as one operation; counts the
// hooks. The operation lock comes from outside and must be created before the
// source (P6): `HostLock lock; TestSource s{deps, lock};`.
class TestSource : public ActivitySource {
public:
    TestSource(const ActivityDeps& deps, ILock& lock)
        : ActivitySource(deps, lock)
    {
    }

    int startCount = 0, timeoutCount = 0, cancelOrderCount = 0;
    OpToken       lastTimeoutToken;
    OperationKind lastTimeoutKind = OperationKind::KeySearch;

    // Runs one operation; the body gets the token.
    template <class Body>
    void run(OperationKind kind, uint64_t limitUs, Body&& body) {
        runOperation(kind, limitUs, std::forward<Body>(body));
    }
    bool isCancelRequested(OpToken t) const { return cancelRequested(t); }

protected:
    void onStart() override { ++startCount; }
    void onOperationTimeout(OpToken t, OperationKind kind) override {
        ++timeoutCount; lastTimeoutToken = t; lastTimeoutKind = kind;
    }
    void onCancelPendingOrder() override { ++cancelOrderCount; }
};

} // namespace ubisum
