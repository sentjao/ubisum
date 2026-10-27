// Ports: per-port buffers, port kinds, the timer port, the round-robin walk
// (event loop spec 9, 15; decisions I1, J8, J12, K4).
#include "core/loop/EventPorts.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/TypeSetPort.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

using namespace ubisum;

namespace {
struct Rig {
    FakePortLock   lock;
    FakeWakeSignal wake;
    FakeFaultSink  faults;
};
}  // namespace

// N = 1: a mailbox, the new event replaces the old (xQueueOverwrite).
TEST(CircularPortBuffer, MailboxReplacesOld) {
    Rig r;
    CircularPortBuffer<int, 1, PortKind::State> p{r.lock, r.wake, r.faults};
    p.post(1, 0);
    p.post(2, 0);
    EXPECT_EQ(p.size(), 1u);
    EXPECT_EQ(*p.take(), 2);
    EXPECT_FALSE(p.take().has_value());
}

// N = 2: the oldest is pushed out; the two freshest arrive in order.
TEST(CircularPortBuffer, RingPushesOutOldest) {
    Rig r;
    CircularPortBuffer<int, 2, PortKind::State> p{r.lock, r.wake, r.faults};
    p.post(1, 0); p.post(2, 0); p.post(3, 0);
    EXPECT_EQ(*p.take(), 2);
    EXPECT_EQ(*p.take(), 3);
    EXPECT_FALSE(p.nonEmpty());
}

// A state port's replacement is normal (a bouncing connector): no fault (J12).
TEST(CircularPortBuffer, StateReplacementIsQuiet) {
    Rig r;
    CircularPortBuffer<int, 1, PortKind::State> p{r.lock, r.wake, r.faults};
    p.post(1, 7); p.post(0, 7); p.post(1, 7);
    EXPECT_EQ(r.faults.records.size(), 0u);
    EXPECT_EQ(*p.take(), 1);              // the last state arrives
}

// A message port's replacement is the source's bug: SourceLimit with the detail
// (the event type for Event ports), recorded outside the port lock (J12, I8).
TEST(CircularPortBuffer, MessageReplacementRecordsSourceLimit) {
    Rig r;
    CircularPortBuffer<int, 1, PortKind::Message> p{r.lock, r.wake, r.faults};
    p.post(1, 42);
    EXPECT_EQ(r.faults.records.size(), 0u);
    p.post(2, 42);
    ASSERT_EQ(r.faults.records.size(), 1u);
    EXPECT_EQ(r.faults.records[0].kind, FaultKind::SourceLimit);
    EXPECT_EQ(r.faults.records[0].detail, 42);
}

// Every post rings, after the lock (spec 5.1 rule 1).
TEST(CircularPortBuffer, PostRings) {
    Rig r;
    CircularPortBuffer<int, 2, PortKind::State> p{r.lock, r.wake, r.faults};
    p.post(1, 0); p.post(2, 0);
    EXPECT_EQ(r.wake.ringCount, 2);
}

// A CircularPortBuffer of the real Event compiles and works (K4: no default ctor needed).
TEST(CircularEventPort, CarriesRealEventsAndOwnsItsTypes) {
    Rig r;
    CircularEventPort<2, PortKind::State> motion{r.lock, r.wake, r.faults,
                                             {EventType::MotionStarted, EventType::MotionStopped}};
    motion.post(Event::createMotionStarted());
    motion.post(Event::createMotionStopped());
    EXPECT_TRUE(motion.owns(EventType::MotionStopped));
    EXPECT_FALSE(motion.owns(EventType::Timer));
    EXPECT_EQ(motion.take()->type(), EventType::MotionStarted);
    EXPECT_EQ(motion.take()->type(), EventType::MotionStopped);
}

TEST(CircularEventPort, MessagePortDetailIsTheEventType) {
    Rig r;
    CircularEventPort<1, PortKind::Message> key{r.lock, r.wake, r.faults,
                                            {EventType::MovementAllowed, EventType::MovementUnverifiable}};
    key.post(Event::createMovementUnverifiable(1));
    key.post(Event::createMovementUnverifiable(2));
    ASSERT_EQ(r.faults.records.size(), 1u);
    EXPECT_EQ(r.faults.records[0].detail, static_cast<uint16_t>(EventType::MovementUnverifiable));
}

// The timer port is not a CircularPortBuffer: a type already in it is not put again, so it
// never overflows (G14, J8). The bit clears at take.
TEST(TypeSetPort, NoDuplicateNoOverflowBitClearsAtTake) {
    FakePortLock lock;
    TypeSetPort p{lock};
    EXPECT_TRUE(p.put(TimerType::Gnss));
    EXPECT_FALSE(p.put(TimerType::Gnss));
    EXPECT_TRUE(p.contains(TimerType::Gnss));
    for (size_t i = 0; i < kTimerTypeCount; ++i) p.put(static_cast<TimerType>(i));  // all types: fits
    EXPECT_EQ(*p.take(), TimerType::Gnss);
    EXPECT_FALSE(p.contains(TimerType::Gnss));
    EXPECT_TRUE(p.put(TimerType::Gnss));   // re-armed with delay 0 inside handle(): laid out again
}

TEST(TimerEventPort, TakesABareNotice) {
    FakePortLock lock;
    TypeSetPort tp{lock};
    TimerEventPort port{tp};
    tp.put(TimerType::Heartbeat);
    auto e = port.take();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->type(), EventType::Timer);
    EXPECT_EQ(e->timer().type, TimerType::Heartbeat);
    EXPECT_FALSE(port.nonEmpty());
}

// Round-robin from where the last take stopped: a chatty port does not starve
// the others; every event waits at most one round (I1).
TEST(PortSet, RoundRobinIsFair) {
    FakeEventPort a{EventType::MotionStarted}, b{EventType::TamperA}, c{EventType::BatteryLow};
    PortSet ports;
    ports.add(a); ports.add(b); ports.add(c);
    for (int i = 0; i < 5; ++i) a.items.push_back(Event::createMotionStarted());
    b.items.push_back(Event::createTamperA());
    c.items.push_back(Event::createBatteryLow());

    std::vector<EventType> order;
    while (auto e = ports.takeNext()) order.push_back(e->type());
    ASSERT_GE(order.size(), 3u);
    EXPECT_EQ(order[0], EventType::MotionStarted);
    EXPECT_EQ(order[1], EventType::TamperA);       // not starved by a's five
    EXPECT_EQ(order[2], EventType::BatteryLow);
    EXPECT_EQ(order.size(), 7u);
}

TEST(PortSet, AnyNonEmptyAndReceiptRouting) {
    FakeEventPort a{EventType::MotionStarted}, cmd{EventType::CmdPing};
    PortSet ports;
    ports.add(a); ports.add(cmd);
    EXPECT_FALSE(ports.anyNonEmpty());
    cmd.items.push_back(Event::createCommand(EventType::CmdPing, 5));
    EXPECT_TRUE(ports.anyNonEmpty());
    auto e = ports.takeNext();
    ports.delivered(*e);
    EXPECT_EQ(cmd.deliveredCount, 1);              // the receipt finds its port by type
    EXPECT_EQ(a.deliveredCount, 0);
}
