#pragma once
#include "CallJournal.h"
#include "core/Services.h"
#include "core/loop/LoopConfig.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Fakes of every service the state machine calls. Each one writes its calls
// with side effects into the shared CallJournal; queries are not journaled.

namespace ubisum {

inline std::string reasonsText(StateReasons r) {
    std::string s;
    for (size_t i = 0; i < kStateReasonCount; ++i) {
        const auto x = static_cast<StateReason>(i);
        if (!r.has(x)) continue;
        if (!s.empty()) s += ",";
        s += reasonName(x);
    }
    return "{" + s + "}";
}

// Time does not move by itself; tests move it.
class FakeClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override { return now; }
    void advanceS(uint64_t s) { now += s * 1'000'000ULL; }
    uint64_t now = 1'000'000'000ULL;  // Not zero: catches "0 means unset" mistakes.
};

class FakeLog : public ILog {
public:
    void write(LogLevel level, const char* tag, const char* fmt, va_list args) override {
        char buf[256];
        std::vsnprintf(buf, sizeof buf, fmt, args);
        lines.push_back(std::string(level == LogLevel::Error ? "E " : "  ") + tag + ": " + buf);
    }
    std::vector<std::string> lines;
};

// The timer table as the machine sees it (IMachineTimers). consume() follows
// TimerTable::disarmIfExpired, tolerance included: armed and due within
// kExpiryToleranceUs of the fake clock -> free the entry and true; otherwise
// the notice is stale -> false. A test compares the two at the boundary.
class FakeTimers : public IMachineTimers {
public:
    FakeTimers(CallJournal& j, FakeClock& clock) : j_(j), clock_(clock) {}

    void arm(TimerType t, uint64_t delayUs) override {
        j_.add("arm(%s,%s)", timerName(t), formatUs(delayUs).c_str());
        table[timerIndex(t)] = Entry{true, clock_.now + delayUs};
    }
    void cancel(TimerType t) override {
        j_.add("cancel(%s)", timerName(t));
        table[timerIndex(t)] = Entry{};
    }
    void cancelAll() override {
        j_.add("cancelAll()");
        table.fill(Entry{});
    }
    bool isArmed(TimerType t) const override { return table[timerIndex(t)].armed; }
    bool consume(TimerType t) override {
        ++consumed[timerIndex(t)];
        Entry& e = table[timerIndex(t)];
        if (!e.armed || e.deadlineUs > clock_.now + kExpiryToleranceUs)
            return false;
        e = Entry{};
        return true;
    }

    // --- For tests ---
    bool     armed(TimerType t) const { return table[timerIndex(t)].armed; }
    uint64_t deadline(TimerType t) const { return table[timerIndex(t)].deadlineUs; }
    // The entry comes due now without moving the clock.
    void     makeDue(TimerType t) { table[timerIndex(t)].deadlineUs = clock_.now; }
    void     lose() { table.fill(Entry{}); }  // A reset.

    struct Entry {
        bool     armed = false;
        uint64_t deadlineUs = 0;
    };
    std::array<Entry, kTimerTypeCount> table{};
    std::array<uint32_t, kTimerTypeCount> consumed{};  // consume() calls per type.

private:
    CallJournal& j_;
    FakeClock&   clock_;
};

class FakeSnapshotStore : public ISnapshotStore {
public:
    explicit FakeSnapshotStore(CallJournal& j) : j_(j) {}

    bool persist(const MachineSnapshot& s) override {
        if (s.position)
        {
            const SnapshotPosition& p = *s.position;
            j_.add("persist(%s/%s%s %s #%u cmd=%u)", stateName(p.state), movementName(p.movement),
                   p.powerMode == PowerMode::Depleted ? " Depleted" : "",
                   reasonsText(p.reasons).c_str(), p.incidentId, s.lastCmdSeq);
        }
        else
        {
            j_.add("persist(no position cmd=%u)", s.lastCmdSeq);
        }
        if (fail) return false;
        if (failNext > 0)
        {
            --failNext;
            return false;
        }
        stored = s;
        ++writes;
        return true;
    }
    std::optional<MachineSnapshot> load() override {
        if (onLoad)
        {
            onLoad();
        }
        return stored;
    }

    std::optional<MachineSnapshot> stored;
    std::function<void()> onLoad;   // Optional: told on every load.
    int  writes = 0;
    bool fail = false;
    int  failNext = 0;  // The next N writes fail, then they succeed again.

private:
    CallJournal& j_;
};

// RTC memory: survives deep sleep, lost on a reset. Not journaled: the
// machine writes it on every transition, like a counter.
class FakeRetainedStore : public IRetainedStore {
public:
    void save(const RetainedState& r) override { stored = r; ++writes; }
    std::optional<RetainedState> load() const override { return stored; }
    void lose() { stored.reset(); }  // A reset.

    std::optional<RetainedState> stored;
    int writes = 0;
};

class FakeOutbox : public IOutbox {
public:
    explicit FakeOutbox(CallJournal& j) : j_(j) {}

    ItemSeq takeSeq() override {
        j_.add("takeSeq()=%u", nextSeq);
        return nextSeq++;
    }
    void enqueue(const OutboxItem& i) override {
        if (i.incidentId != 0)
        {
            j_.add("enqueue(%s #%u) seq=%u", messageName(i.type), i.incidentId, i.seq);
        }
        else
        {
            j_.add("enqueue(%s) seq=%u", messageName(i.type), i.seq);
        }
        items.push_back(i);
    }
    void requestSession() override { j_.add("requestSession()"); ++sessions; }
    bool isEmpty() const override { return !holdsUnsent; }

    // Items wait to be sent: the test says so. `items` keeps every item
    // ever queued, sent or not.
    bool holdsUnsent = false;
    // The number takeSeq() gives next: a test reads a new incident's number
    // ahead -- it is the first number its transition takes.
    ItemSeq nextSeq = 1;

    // The last message of a type, or nullptr.
    const OutboxItem* last(MessageType t) const {
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            if (it->type == t) return &*it;
        return nullptr;
    }
    int countOf(MessageType t) const {
        int n = 0;
        for (const auto& i : items) n += i.type == t ? 1 : 0;
        return n;
    }

    std::vector<OutboxItem> items;
    int sessions = 0;

private:
    CallJournal& j_;
};

class FakeMotionSensor : public IMotionSensor {
public:
    explicit FakeMotionSensor(CallJournal& j) : j_(j) {}
    void setMode(SensorMode m, SensorProfile p) override {
        j_.add("sensor(%s,%s)", sensorModeName(m), sensorProfileName(p));
        mode = m;
        profile = p;
        if (onSetMode)
        {
            onSetMode(m, p);
        }
    }
    SensorMode    mode = SensorMode::Off;
    SensorProfile profile = SensorProfile::Guard;
    // Optional: the sensor reacts to a new mode, e.g. posts a motion event to
    // its port while the machine is still handling (assembly tests).
    std::function<void(SensorMode, SensorProfile)> onSetMode;

private:
    CallJournal& j_;
};

class FakeAuthorization : public IMovementAuthorization {
public:
    explicit FakeAuthorization(CallJournal& j) : j_(j) {}
    void requestCheck(AuthOp op) override { j_.add("requestCheck(%u)", op); active = op; }
    void cancel(AuthOp op) override {
        j_.add("cancelCheck(%u)", op);
        if (active == op) active = 0;
    }
    // For tests: a search the machine started and has not cancelled.
    bool isSearching() const { return active != 0; }
    AuthOp active = 0;

private:
    CallJournal& j_;
};

class FakeTamperMonitor : public ITamperMonitor {
public:
    explicit FakeTamperMonitor(CallJournal& j) : j_(j) {}
    void retireBrokenLoops() override { j_.add("retireBrokenLoops()"); }

private:
    CallJournal& j_;
};

class FakePositioning : public IPositioning {
public:
    explicit FakePositioning(CallJournal& j) : j_(j) {}
    void captureParkingPoint() override { j_.add("captureParkingPoint()"); }
    void requestTrackPoint() override { j_.add("requestTrackPoint()"); }
    void cancel() override { j_.add("cancelPositioning()"); }

private:
    CallJournal& j_;
};

class FakeCommandReply : public ICommandReply {
public:
    explicit FakeCommandReply(CallJournal& j) : j_(j) {}
    // "ack(seq)" and "nack(seq,reason)" first, so that a test can look for
    // them alone; then what the refusal names, the incident if any, and the
    // outcome's own item number.
    void ack(CmdSeq seq, ItemSeq item, IncidentId incident) override
    {
        j_.add("ack(%u)%s item=%u", seq, incidentText(incident).c_str(), item);
        lastItem = item;
    }
    void nack(CmdSeq seq, ItemSeq item, const CommandRefusal& r, IncidentId incident) override
    {
        lastItem = item;
        std::string invalid;
        if (r.reason == NackReason::InvalidCommand)
        {
            invalid = std::string(" ") + invalidReasonName(r.invalid) + " field " + std::to_string(r.field);
        }
        j_.add("nack(%u,%s)%s%s item=%u", seq, nackReasonName(r.reason), invalid.c_str(),
               incidentText(incident).c_str(), item);
    }

    ItemSeq lastItem = 0;   // The item number of the last outcome.

private:
    static std::string incidentText(IncidentId incident)
    {
        return incident != 0 ? " #" + std::to_string(incident) : std::string();
    }

    CallJournal& j_;
};

class FakeOta : public IOta {
public:
    explicit FakeOta(CallJournal& j) : j_(j) {}
    uint64_t updateLimitUs(CmdSeq) const override { return limitUs; }
    void startUpdate(CmdSeq seq) override { j_.add("startUpdate(%u)", seq); }
    void abortUpdate() override { j_.add("abortUpdate()"); }
    void reboot() override { j_.add("reboot()"); }
    uint64_t limitUs = 5ULL * 60 * 1'000'000;

private:
    CallJournal& j_;
};

class FakeConfigStore : public IConfigStore {
public:
    explicit FakeConfigStore(CallJournal& j) : j_(j) {}
    const MachineConfig& machine() const override { return config; }
    bool applyTrial(CmdSeq seq) override { j_.add("applyTrial(%u)", seq); return accept; }
    MachineConfig config;
    bool accept = true;

private:
    CallJournal& j_;
};

class FakePowerStatus : public IPowerStatus {
public:
    bool canUpdate() const override { return updateAllowed; }
    bool updateAllowed = true;
};

class FakeDiagnostics : public IDiagnostics {
public:
    void increment(Counter c) override { ++counts[static_cast<size_t>(c)]; }
    void addTimeInState(State s, uint64_t us) override { timeInState[static_cast<size_t>(s)] += us; }
    uint32_t operator[](Counter c) const { return counts[static_cast<size_t>(c)]; }
    std::array<uint32_t, kCounterCount> counts{};
    std::array<uint64_t, 6> timeInState{};
};

// The fault record as the machine sees it (IFaultBacklog): two answers the
// test sets. The real FaultRecorder answers in the assembly tests.
class FakeFaultBacklog : public IFaultBacklog {
public:
    bool outstanding = false;
    bool newDegrading = false;
    bool hasOutstandingRows() const override { return outstanding || newDegrading; }
    bool hasNewDegradingRows() const override { return newDegrading; }
};

// Comm policy with the HLD reference values (section 6.2): every 30 s on the
// move; a stopped incident goes up the ladder 0, +1, +10, +60 minutes.
class FakeCommPolicy : public ICommPolicy {
public:
    static constexpr uint64_t kMovingUs = 30'000'000ULL;
    static constexpr uint64_t kLadderUs[4] = {0, 60'000'000ULL, 600'000'000ULL, 3'600'000'000ULL};
    static constexpr uint64_t kHeartbeatUs = 12ULL * 3600 * 1'000'000;

    std::optional<uint64_t> gnssDelayUs(const CommContext& c) const override { return delay(c); }
    std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const override { return delay(c); }
    uint64_t heartbeatIntervalUs(const CommContext&) const override { return kHeartbeatUs; }

private:
    static std::optional<uint64_t> delay(const CommContext& c) {
        if (c.movement == Movement::Moving) return kMovingUs;
        if (c.incidentTxStep < 4) return kLadderUs[c.incidentTxStep];
        return std::nullopt;
    }
};

} // namespace ubisum
