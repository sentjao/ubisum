// The ports of the event sources: each method puts its own event, with its
// data, into its own port; a message port records a replacement, a state port
// replaces quietly; the charge is one state; two tamper loops never replace
// each other; the fault port's flag. The commands' port, the command
// processor, has its own tests.
#include "commands/FakeCommandSeqView.h"
#include "commands/FakeConfigIntake.h"
#include "commands/FakeOtaIntake.h"
#include "commands/FakePowerModeView.h"
#include "core/commands/CommandProcessor.h"
#include "core/loop/ports/BindingPort.h"
#include "core/loop/ports/FaultEventPort.h"
#include "core/loop/ports/KeySearchPort.h"
#include "core/loop/ports/MotionPort.h"
#include "core/loop/ports/OtaPort.h"
#include "core/loop/ports/PowerPort.h"
#include "core/loop/ports/TamperPort.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakePortLock.h"
#include "loop/FakeWakeSignal.h"
#include "services/FakeDiagnostics.h"
#include <gtest/gtest.h>

#include <functional>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

struct Ports {
    FakePortLock   locks[8];
    FakeWakeSignal wake;
    FakeFaultSink  faults;

    FakeCommandSeqView commandSeq;
    FakePowerModeView  powerMode;
    FakeConfigIntake   configIntake;
    FakeOtaIntake      otaIntake;
    FakeDiagnostics    diagnostics;

    BindingPort    binding{locks[0], wake, faults};
    MotionPort     motion{locks[1], wake, faults};
    KeySearchPort  key{locks[2], wake, faults};
    TamperPort     tamper{locks[3], locks[4], wake, faults};
    PowerPort      power{locks[5], locks[6], wake, faults};
    OtaPort        ota{locks[7], wake, faults};
    CommandProcessor commands{CommandProcessorDeps{commandSeq, powerMode, configIntake, otaIntake, diagnostics,
                                                   faults}};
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

// Every event type but the timer's belongs to exactly one port -- a source's
// or the command processor: delivered() finds its port by type.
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
