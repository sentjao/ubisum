// The ports of the event sources: each method puts its own event, with its
// data, into its own port; a message port records a replacement, a state port
// replaces quietly; the charge is one state; two tamper loops never replace
// each other; the command port's receipt; the fault port's flag.
#include "core/loop/SourcePorts.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

#include <functional>
#include <string>
#include <vector>

using namespace ubisum;

namespace {

struct Ports {
    FakePortLock   locks[9];
    FakeWakeSignal wake;
    FakeFaultSink  faults;

    BindingPort    binding{locks[0], wake, faults};
    MotionPort     motion{locks[1], wake, faults};
    KeySearchPort  key{locks[2], wake, faults};
    TamperPort     tamper{locks[3], locks[4], wake, faults};
    PowerPort      power{locks[5], locks[6], wake, faults};
    OtaPort        ota{locks[7], wake, faults};
    CommandPort    commands{locks[8], wake, faults};
    FaultEventPort fault{wake};

    std::vector<IEventPort*> all()
    {
        return {&binding, &motion, &key, &tamper, &power, &ota, &commands, &fault};
    }
};

struct Method {
    const char* name;
    std::function<void(Ports&)> call;
    std::function<IEventPort&(Ports&)> port;
    Event expected;
};

const std::vector<Method>& methods()
{
    static const std::vector<Method> m = {
        {"bindingComplete", [](Ports& p) { p.binding.bindingComplete(); },
         [](Ports& p) -> IEventPort& { return p.binding; }, Event::createBindingComplete()},
        {"motionStarted", [](Ports& p) { p.motion.motionStarted(); },
         [](Ports& p) -> IEventPort& { return p.motion; }, Event::createMotionStarted()},
        {"motionStopped", [](Ports& p) { p.motion.motionStopped(); },
         [](Ports& p) -> IEventPort& { return p.motion; }, Event::createMotionStopped()},
        {"movementAllowed", [](Ports& p) { p.key.movementAllowed(41, KeyKind::Phone, 9); },
         [](Ports& p) -> IEventPort& { return p.key; }, Event::createMovementAllowed(41, KeyKind::Phone, 9)},
        {"movementUnverifiable", [](Ports& p) { p.key.movementUnverifiable(42); },
         [](Ports& p) -> IEventPort& { return p.key; }, Event::createMovementUnverifiable(42)},
        {"tamperA", [](Ports& p) { p.tamper.tamperA(); },
         [](Ports& p) -> IEventPort& { return p.tamper; }, Event::createTamperA()},
        {"tamperB", [](Ports& p) { p.tamper.tamperB(); },
         [](Ports& p) -> IEventPort& { return p.tamper; }, Event::createTamperB()},
        {"batteryReserve", [](Ports& p) { p.power.batteryReserve(); },
         [](Ports& p) -> IEventPort& { return p.power; }, Event::createBatteryReserve()},
        {"batteryRecovered", [](Ports& p) { p.power.batteryRecovered(); },
         [](Ports& p) -> IEventPort& { return p.power; }, Event::createBatteryRecovered()},
        {"externalPowerConnected", [](Ports& p) { p.power.externalPowerConnected(); },
         [](Ports& p) -> IEventPort& { return p.power; }, Event::createExternalPowerConnected()},
        {"externalPowerDisconnected", [](Ports& p) { p.power.externalPowerDisconnected(); },
         [](Ports& p) -> IEventPort& { return p.power; }, Event::createExternalPowerDisconnected()},
        {"otaFinished", [](Ports& p) { p.ota.otaFinished(OtaOutcome::Error); },
         [](Ports& p) -> IEventPort& { return p.ota; }, Event::createOtaFinished(OtaOutcome::Error)},
        {"cmdStolen", [](Ports& p) { p.commands.cmdStolen(11); },
         [](Ports& p) -> IEventPort& { return p.commands; }, Event::createCommand(EventType::CmdStolen, 11)},
        {"cmdCloseIncident", [](Ports& p) { p.commands.cmdCloseIncident(12, 3); },
         [](Ports& p) -> IEventPort& { return p.commands; }, Event::createCloseIncident(12, 3)},
        {"cmdSetConfig", [](Ports& p) { p.commands.cmdSetConfig(13); },
         [](Ports& p) -> IEventPort& { return p.commands; }, Event::createCommand(EventType::CmdSetConfig, 13)},
        {"cmdOta", [](Ports& p) { p.commands.cmdOta(14); },
         [](Ports& p) -> IEventPort& { return p.commands; }, Event::createCommand(EventType::CmdOta, 14)},
        {"cmdCloseStolen", [](Ports& p) { p.commands.cmdCloseStolen(15, 3); },
         [](Ports& p) -> IEventPort& { return p.commands; }, Event::createCloseStolen(15, 3)},
        {"cmdRefused",
         [](Ports& p) {
             p.commands.cmdRefused(16, CommandRefusal{NackReason::InvalidCommand, InvalidReason::FieldMissing, 2});
         },
         [](Ports& p) -> IEventPort& { return p.commands; },
         Event::createRefused(16, CommandRefusal{NackReason::InvalidCommand, InvalidReason::FieldMissing, 2})},
        {"faultRecorded", [](Ports& p) { p.fault.faultRecorded(); },
         [](Ports& p) -> IEventPort& { return p.fault; }, Event::createFaultRecorded()},
    };
    return m;
}

} // namespace

// Each method: its own event with its data, in its own port only, and a ring.
TEST(SourcePorts, EveryMethodPutsItsEventIntoItsPort)
{
    for (const Method& m : methods())
    {
        SCOPED_TRACE(m.name);
        Ports p;
        m.call(p);
        EXPECT_EQ(p.wake.ringCount, 1);
        IEventPort& own = m.port(p);
        for (IEventPort* other : p.all())
        {
            if (other != &own)
            {
                EXPECT_FALSE(other->nonEmpty()) << "an event in another port";
            }
        }
        const std::optional<Event> e = own.take();
        ASSERT_TRUE(e.has_value());
        EXPECT_TRUE(*e == m.expected) << eventName(e->type());
        EXPECT_TRUE(own.owns(e->type()));
        EXPECT_FALSE(own.nonEmpty());
    }
}

// Every event type but the timer's belongs to exactly one source port: the
// loop's receipt finds its port by type.
TEST(SourcePorts, EveryEventTypeHasOnePort)
{
    Ports p;
    for (size_t i = 0; i < kEventTypeCount; ++i)
    {
        const auto t = static_cast<EventType>(i);
        int owners = 0;
        for (IEventPort* port : p.all())
        {
            if (port->owns(t))
            {
                ++owners;
            }
        }
        EXPECT_EQ(owners, t == EventType::Timer ? 0 : 1) << eventName(t);
    }
}

// A message is a separate fact: a second one before the loop took the first
// is the source's bug, recorded with the event type.
TEST(SourcePorts, MessagePortsRecordAReplacement)
{
    Ports p;
    p.binding.bindingComplete();
    p.binding.bindingComplete();
    p.key.movementUnverifiable(1);
    p.key.movementAllowed(2, KeyKind::Token, 3);
    p.ota.otaFinished(OtaOutcome::Error);
    p.ota.otaFinished(OtaOutcome::Success);
    ASSERT_EQ(p.faults.records.size(), 3u);
    for (const FakeFaultSink::Entry& r : p.faults.records)
    {
        EXPECT_EQ(r.kind, FaultKind::SourceLimit);
    }
    EXPECT_EQ(p.faults.records[0].detail, static_cast<uint16_t>(EventType::BindingComplete));
    EXPECT_EQ(p.faults.records[1].detail, static_cast<uint16_t>(EventType::MovementAllowed));
    EXPECT_EQ(p.faults.records[2].detail, static_cast<uint16_t>(EventType::OtaFinished));
    EXPECT_TRUE(*p.key.take() == Event::createMovementAllowed(2, KeyKind::Token, 3)) << "the newer one stays";
}

// A state replaces quietly; motion keeps the two latest, in order.
TEST(SourcePorts, StatePortsReplaceQuietly)
{
    Ports p;
    p.motion.motionStarted();
    p.motion.motionStopped();
    p.motion.motionStarted();
    p.tamper.tamperA();
    p.tamper.tamperA();
    p.power.batteryReserve();
    p.power.batteryRecovered();
    p.power.externalPowerConnected();
    p.power.externalPowerDisconnected();
    EXPECT_TRUE(p.faults.records.empty());
    EXPECT_EQ(p.motion.take()->type(), EventType::MotionStopped);
    EXPECT_EQ(p.motion.take()->type(), EventType::MotionStarted);
    EXPECT_FALSE(p.motion.nonEmpty());
}

// The two loops are two facts: neither replaces the other; the port gives
// both, one per take.
TEST(SourcePorts, TamperLoopsDoNotReplaceEachOther)
{
    Ports p;
    p.tamper.tamperB();
    p.tamper.tamperA();
    std::vector<EventType> taken;
    while (const std::optional<Event> e = p.tamper.take())
    {
        taken.push_back(e->type());
    }
    ASSERT_EQ(taken.size(), 2u);
    EXPECT_NE(taken[0], taken[1]);
}

// The charge is one state: the latest of reserve and recovered is what
// the loop takes. External power is another state, beside it.
TEST(SourcePorts, ChargeIsOneState)
{
    Ports p;
    p.power.batteryReserve();
    p.power.batteryRecovered();
    p.power.externalPowerConnected();
    std::vector<EventType> taken;
    while (const std::optional<Event> e = p.power.take())
    {
        taken.push_back(e->type());
    }
    ASSERT_EQ(taken.size(), 2u);
    EXPECT_TRUE((taken[0] == EventType::BatteryRecovered && taken[1] == EventType::ExternalPowerConnected) ||
                (taken[1] == EventType::BatteryRecovered && taken[0] == EventType::ExternalPowerConnected));

    p.power.batteryRecovered();
    p.power.batteryReserve();
    EXPECT_EQ(p.power.take()->type(), EventType::BatteryReserve);
    EXPECT_FALSE(p.power.nonEmpty());
}

// Two buffers of one port are taken in turn: a buffer that gets a new event
// before every take cannot hold the other back.
TEST(SourcePorts, TwoBuffersOfAPortAreTakenInTurn)
{
    Ports p;
    p.power.externalPowerConnected();
    std::vector<EventType> taken;
    for (int i = 0; i < 3; ++i)
    {
        p.power.batteryReserve();   // the charge always has something
        taken.push_back(p.power.take()->type());
    }
    ASSERT_EQ(taken.size(), 3u);
    EXPECT_TRUE(taken[0] == EventType::ExternalPowerConnected || taken[1] == EventType::ExternalPowerConnected)
        << "external power waited behind the charge";
}

// The five command methods, for the receipt tests.
const std::vector<Method>& commandMethods()
{
    static const std::vector<Method> m = [] {
        std::vector<Method> c;
        for (const Method& x : methods())
        {
            if (x.expected.isCommand())
            {
                c.push_back(x);
            }
        }
        return c;
    }();
    return m;
}

// The receipt of every command: not handled from the moment it is put until
// the loop calls delivered() for it; another event's receipt does not count.
TEST(SourcePorts, CommandReceipt)
{
    ASSERT_EQ(commandMethods().size(), 6u);
    for (const Method& m : commandMethods())
    {
        SCOPED_TRACE(m.name);
        Ports p;
        EXPECT_TRUE(p.commands.lastCommandHandled()) << "nothing put yet";
        m.call(p);
        EXPECT_FALSE(p.commands.lastCommandHandled());
        const std::optional<Event> e = p.commands.take();
        ASSERT_TRUE(e.has_value());
        EXPECT_FALSE(p.commands.lastCommandHandled()) << "taken, not yet handled";
        p.commands.delivered(Event::createMotionStarted());
        EXPECT_FALSE(p.commands.lastCommandHandled());
        p.commands.delivered(*e);
        EXPECT_TRUE(p.commands.lastCommandHandled());
        EXPECT_TRUE(p.faults.records.empty());
    }
}

// The processor breaks its rule while the loop is inside handle() of the last
// command: the port had room, so nothing is replaced. The early command is
// still recorded, and the late receipt of the first command does not answer
// for the second.
TEST(SourcePorts, EarlyCommandKeepsTheReceiptForTheLastOne)
{
    Ports p;
    p.commands.cmdCloseIncident(1, 3);
    const std::optional<Event> first = p.commands.take();
    ASSERT_TRUE(first.has_value());
    p.commands.cmdStolen(2);
    ASSERT_EQ(p.faults.records.size(), 1u);
    EXPECT_EQ(p.faults.records[0].kind, FaultKind::SourceLimit);
    EXPECT_EQ(p.faults.records[0].detail, static_cast<uint16_t>(EventType::CmdStolen));

    p.commands.delivered(*first);
    EXPECT_FALSE(p.commands.lastCommandHandled()) << "the first command's receipt answered for the second";
    const std::optional<Event> second = p.commands.take();
    ASSERT_TRUE(second.has_value());
    EXPECT_TRUE(*second == Event::createCommand(EventType::CmdStolen, 2));
    EXPECT_FALSE(p.commands.lastCommandHandled());
    p.commands.delivered(*second);
    EXPECT_TRUE(p.commands.lastCommandHandled());
    EXPECT_EQ(p.faults.records.size(), 1u);
}

// The processor breaks its rule before the loop took the last command: the
// newer one replaces it. Both facts are recorded -- the broken rule and the
// replacement -- and the receipt waits for the newer one.
TEST(SourcePorts, EarlyCommandIntoAFullPortReplacesTheLastOne)
{
    Ports p;
    p.commands.cmdCloseIncident(1, 3);
    p.commands.cmdStolen(2);
    ASSERT_EQ(p.faults.records.size(), 2u);
    for (const FakeFaultSink::Entry& r : p.faults.records)
    {
        EXPECT_EQ(r.kind, FaultKind::SourceLimit);
        EXPECT_EQ(r.detail, static_cast<uint16_t>(EventType::CmdStolen));
    }
    const std::optional<Event> e = p.commands.take();
    ASSERT_TRUE(e.has_value());
    EXPECT_TRUE(*e == Event::createCommand(EventType::CmdStolen, 2)) << "the newer one stays";
    EXPECT_FALSE(p.commands.nonEmpty());
    p.commands.delivered(*e);
    EXPECT_TRUE(p.commands.lastCommandHandled());
}

// A flag: several faults before the loop takes it are one event; every fault
// rings.
TEST(SourcePorts, FaultFlagMergesFaults)
{
    Ports p;
    p.fault.faultRecorded();
    p.fault.faultRecorded();
    p.fault.faultRecorded();
    EXPECT_EQ(p.wake.ringCount, 3);
    ASSERT_TRUE(p.fault.take().has_value());
    EXPECT_FALSE(p.fault.take().has_value());
    EXPECT_FALSE(p.fault.nonEmpty());
    p.fault.faultRecorded();
    EXPECT_TRUE(p.fault.nonEmpty());
}
