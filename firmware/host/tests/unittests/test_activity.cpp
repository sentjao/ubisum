// ActivitySource, runOperation and ActivityRegistry (event loop spec 5.6, 15;
// decisions I3, J1, J4, J7, J16, L2, L9).
#include "core/loop/ActivityRegistry.h"
#include "core/loop/LoopConfig.h"
#include "core/loop/OpToken.h"
#include "loop/ActivityRig.h"
#include "loop/HostLock.h"
#include "loop/TestSource.h"
#include <gtest/gtest.h>

#include <memory>
#include <thread>

using namespace ubisum;
using namespace ubisum::fakes;

TEST(Activity, BusyOnlyInsideTheBody) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    EXPECT_FALSE(s.busy());
    bool busyInside = false;
    s.run(OperationKind::KeySearch, 100, [&](OpToken t) {
        busyInside = s.busy();
        EXPECT_NE(t.id, 0u);
    });
    EXPECT_TRUE(busyInside);
    EXPECT_FALSE(s.busy());
}

// Exceptions are off: every return from the body reaches the end (J1).
TEST(Activity, EarlyReturnFromBodyStillEndsTheOperation) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    bool consumed = false;         // e.g. consume() == false (not const: MSVC C4127)
    bool afterReturn = false;
    s.run(OperationKind::BatteryCheck, 100, [&](OpToken) {
        if (!consumed) return;
        afterReturn = true;
    });
    EXPECT_FALSE(afterReturn);
    EXPECT_FALSE(s.busy());
}

// The start of an operation rings the loop (P2): a loop waiting with no guard
// moment recomputes its wait with this operation's deadline. The end rings too
// (J4): an operation that ends without an event must not leave the loop waiting
// until the guard limit.
TEST(Activity, StartAndEndOfOperationRing)
{
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    const int before = r.wake.ringCount;
    int insideBody = -1;
    s.run(OperationKind::BatteryCheck, 100, [&](OpToken)
    {
        insideBody = r.wake.ringCount;
    });
    EXPECT_EQ(insideBody, before + 1);           // rung on entry, before the body
    EXPECT_EQ(r.wake.ringCount, before + 2);     // and on the end
}

TEST(Activity, StartRegistersThenCallsOnStart) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    EXPECT_EQ(s.startCount, 1);
    bool seenBusy = false;
    s.run(OperationKind::KeySearch, 100, [&](OpToken) { seenBusy = r.reg.anyBusy(); });
    EXPECT_TRUE(seenBusy);   // the registry knows the source
}

// A second start() would close the intrusive list into a ring: recorded and
// ignored, no reboot (K11, I9).
TEST(Activity, DoubleRegistrationIsAContractViolation) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.start({});
    EXPECT_EQ(r.faults.countContract(ContractViolationKind::DoubleRegistration), 1);
    EXPECT_FALSE(r.reg.anyBusy());   // the list is not a ring: this returns
}

// After the loop started, the list is walked without a lock: a late add would
// race it (J16).
TEST(Activity, RegistrationAfterLoopStartIsRefused) {
    ActivityRig r;
    HostLock earlyLock, lateLock;
    TestSource early{r.deps, earlyLock}, late{r.deps, lateLock};
    early.start({});
    r.reg.markLoopStarted();
    late.start({});
    EXPECT_EQ(r.faults.countContract(ContractViolationKind::RegistrationAfterLoopStart), 1);
    bool seen = true;
    late.run(OperationKind::KeySearch, 100, [&](OpToken) { seen = r.reg.anyBusy(); });
    EXPECT_FALSE(seen);              // the late source is not in the list
}

TEST(Activity, CheckGuardsWarnsOnceAndRecordsTheKind) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.run(OperationKind::KeySearch, 100, [&](OpToken t) {
        r.reg.checkGuards(50);                       // before the deadline
        EXPECT_EQ(s.timeoutCount, 0);
        r.reg.checkGuards(100);                      // at the deadline
        EXPECT_EQ(s.timeoutCount, 1);
        EXPECT_EQ(s.lastTimeoutToken.id, t.id);
        EXPECT_EQ(s.lastTimeoutKind, OperationKind::KeySearch);
        EXPECT_TRUE(s.isCancelRequested(t));         // warned = cancel requested
        r.reg.checkGuards(200);                      // once per operation
        EXPECT_EQ(s.timeoutCount, 1);
    });
    EXPECT_EQ(r.faults.count(FaultKind::OperationTimeout), 1);
    EXPECT_EQ(r.faults.records[0].detail, static_cast<uint16_t>(OperationKind::KeySearch));
}

// A new operation has a new id: it is not "already warned" (I3).
TEST(Activity, NewOperationWarnsAgainAndOldTokenIsNotCancelled) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    OpToken first;
    s.run(OperationKind::GnssFix, 100, [&](OpToken t) { first = t; r.reg.checkGuards(150); });
    r.clock.now = 300;
    s.run(OperationKind::CellScan, 100, [&](OpToken t) {
        EXPECT_NE(t.id, first.id);
        EXPECT_FALSE(s.isCancelRequested(t));
        EXPECT_FALSE(s.isCancelRequested(first));    // a stale token is never "requested"
        r.reg.checkGuards(400);
    });
    EXPECT_EQ(s.timeoutCount, 2);
    EXPECT_EQ(s.lastTimeoutKind, OperationKind::CellScan);
}

TEST(Activity, StuckOperationAfterGrace) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.run(OperationKind::CellScan, 100, [&](OpToken) {
        EXPECT_FALSE(r.reg.stuckOperation(100 + kOperationGraceUs).has_value());  // not warned yet
        r.reg.checkGuards(100);
        EXPECT_FALSE(r.reg.stuckOperation(100).has_value());                      // within grace
        auto stuck = r.reg.stuckOperation(100 + kOperationGraceUs);
        ASSERT_TRUE(stuck.has_value());
        EXPECT_EQ(*stuck, OperationKind::CellScan);
    });
    EXPECT_FALSE(r.reg.stuckOperation(100 + kOperationGraceUs).has_value());       // ended
}

// Before the warning: the deadline; after it: the end of the grace, never a
// past moment (K10).
TEST(Activity, NextGuardCheckIsDeadlineThenGrace) {
    ActivityRig r;
    HostLock aLock, bLock;
    TestSource a{r.deps, aLock}, b{r.deps, bLock};
    a.start({}); b.start({});
    EXPECT_FALSE(r.reg.nextGuardCheck().has_value());
    a.run(OperationKind::GnssFix, 500, [&](OpToken) {
        b.run(OperationKind::Session, 300, [&](OpToken) {
            EXPECT_EQ(*r.reg.nextGuardCheck(), 300u);
            r.reg.checkGuards(300);                  // b warned
            EXPECT_EQ(*r.reg.nextGuardCheck(), 500u);  // a's deadline is nearer than b's grace
        });
    });
}

// requestCancel() asks the running operation to stop AND drops a pending order
// that has not started (L9).
TEST(Activity, RequestCancelReachesRunningOperationAndPendingOrder) {
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.requestCancel();                               // nothing running: only the order
    EXPECT_EQ(s.cancelOrderCount, 1);
    s.run(OperationKind::KeySearch, 100, [&](OpToken t) {
        EXPECT_FALSE(s.isCancelRequested(t));        // an earlier cancel does not leak in
        s.requestCancel();
        EXPECT_TRUE(s.isCancelRequested(t));
    });
    EXPECT_EQ(s.cancelOrderCount, 2);
}

// One operation at a time: a nested runOperation would clear busy() under the
// running body (L2). Our bug, so a reboot (assert) is the right reaction.
TEST(ActivityDeathTest, NestedOperationAsserts) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    const auto nestOperations = []
    {
        ActivityRig r;
        HostLock sLock;
        TestSource s{r.deps, sLock};
        s.start({});
        s.run(OperationKind::MotionRead, 100, [&](OpToken)
        {
            s.run(OperationKind::PmuRead, 100, [](OpToken) {});
        });
    };
    EXPECT_DEATH(nestOperations(), "nested runOperation");
}

// Every chip that posts events has its own operation kind (J5).
TEST(Activity, DriverKindsExist) {
    EXPECT_STREQ(operationName(OperationKind::MotionRead), "MotionRead");
    EXPECT_STREQ(operationName(OperationKind::PmuRead), "PmuRead");
}

// --- review-3 (P5, P7, P8) -----------------------------------------------------

// A refused registration must not start the source: a source the loop cannot
// see would run operations the sleep decision never hears of (P5).
TEST(Activity, DoubleStartCallsOnStartOnce)
{
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.start({});
    EXPECT_EQ(s.startCount, 1);
    EXPECT_EQ(r.faults.countContract(ContractViolationKind::DoubleRegistration), 1);
}

TEST(Activity, LateStartDoesNotStartTheSource)
{
    ActivityRig r;
    HostLock lateLock;
    TestSource late{r.deps, lateLock};
    r.reg.markLoopStarted();
    late.start({});
    EXPECT_EQ(late.startCount, 0);
    EXPECT_EQ(r.faults.countContract(ContractViolationKind::RegistrationAfterLoopStart), 1);
}

// add() and markLoopStarted() are under one lock (P5): a start() racing the
// loop's start is either in the list or refused and recorded -- never both,
// never neither. Meant for ThreadSanitizer as much as for the assertions.
TEST(ActivityThreads, StartRacingTheLoopStartIsAddedOrRefused)
{
    for (int i = 0; i < 200; ++i)
    {
        ActivityRig r;
        HostLock sLock;
        TestSource s{r.deps, sLock};
        std::thread starter([&] { s.start({}); });
        r.reg.markLoopStarted();
        starter.join();

        const bool refused = r.faults.countContract(ContractViolationKind::RegistrationAfterLoopStart) == 1;
        bool seenBusy = false;
        s.run(OperationKind::KeySearch, 100, [&](OpToken) { seenBusy = r.reg.anyBusy(); });
        EXPECT_NE(seenBusy, refused) << "iteration " << i;          // in the list XOR refused
        EXPECT_EQ(s.startCount, refused ? 0 : 1) << "iteration " << i;
    }
}

// The registry must never touch a source after the source is gone (P7). The
// source lives on the heap so that AddressSanitizer poisons its memory when it
// is freed: without the fix, the walk below and the list's own destructor
// write into freed memory, and the sanitizer build stops here.
TEST(Activity, DestroyedSourceLeavesTheRegistry)
{
    ActivityRig r;
    HostLock sLock;
    auto s = std::make_unique<TestSource>(r.deps, sLock);
    s->start({});
    s.reset();
    EXPECT_FALSE(r.reg.anyBusy());
    EXPECT_FALSE(r.reg.nextGuardCheck().has_value());
    EXPECT_EQ(r.faults.countContract(ContractViolationKind::DestroyedAfterLoopStart), 0);
}

// After the loop started the loop walks the list without a lock: a destruction
// then raced it. On the board sources never die, so it is recorded (P7).
TEST(Activity, DestructionAfterLoopStartIsAContractViolation)
{
    ActivityRig r;
    HostLock sLock;
    auto s = std::make_unique<TestSource>(r.deps, sLock);
    s->start({});
    r.reg.markLoopStarted();
    s.reset();
    EXPECT_EQ(r.faults.countContract(ContractViolationKind::DestroyedAfterLoopStart), 1);
    EXPECT_FALSE(r.reg.anyBusy());
}

// The loop was busy in a long handle() and looked 6 s after the deadline: the
// warning comes now, and the operation still gets its full grace to stop
// softly -- counted from the warning, not from the deadline (P8).
TEST(Activity, GraceCountsFromTheWarningNotFromTheDeadline)
{
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    constexpr uint64_t kLimit = 2'000'000;              // deadline = 2 s (clock at 0)
    constexpr uint64_t kLate  = kLimit + 6'000'000;      // first look: 8 s
    s.run(OperationKind::CellScan, kLimit, [&](OpToken t)
    {
        r.reg.checkGuards(kLate);
        EXPECT_TRUE(s.isCancelRequested(t));                                   // warned now
        EXPECT_FALSE(r.reg.stuckOperation(kLate).has_value());                 // not in the same pass
        EXPECT_EQ(*r.reg.nextGuardCheck(), kLate + kOperationGraceUs);        // a future moment (K10)
        EXPECT_FALSE(r.reg.stuckOperation(kLate + kOperationGraceUs - 1).has_value());
        auto stuck = r.reg.stuckOperation(kLate + kOperationGraceUs);
        ASSERT_TRUE(stuck.has_value());
        EXPECT_EQ(*stuck, OperationKind::CellScan);
    });
}

// How late the guard looked goes to the health report (P8): a loop that is
// often seconds late is starved -- the server should see it.
TEST(Activity, GuardLatenessIsNoted)
{
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.run(OperationKind::CellScan, 2'000'000, [&](OpToken)
    {
        r.reg.checkGuards(8'000'000);
    });
    EXPECT_EQ(r.faults.lateNotes, 1);
    EXPECT_EQ(r.faults.maxLateUs, 6'000'000u);
}

// An owner's own cancel (L9) is not the guard's warning: it does not start the
// grace count to a forced sleep (P8).
TEST(Activity, OwnerCancelDoesNotStartTheGrace)
{
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    s.run(OperationKind::GnssFix, 100'000'000, [&](OpToken)
    {
        s.requestCancel();
        EXPECT_FALSE(r.reg.stuckOperation(kOperationGraceUs + 1).has_value());
        EXPECT_EQ(*r.reg.nextGuardCheck(), 100'000'000u);   // still the deadline
    });
}

// Each start counts, so a look can tell "was busy in between" (P4).
TEST(Activity, OperationsStartedCountsEveryEntry)
{
    ActivityRig r;
    HostLock sLock;
    TestSource s{r.deps, sLock};
    s.start({});
    EXPECT_EQ(s.operationsStarted(), 0u);
    s.run(OperationKind::KeySearch, 100, [](OpToken) {});
    s.run(OperationKind::KeySearch, 100, [](OpToken) {});
    EXPECT_EQ(s.operationsStarted(), 2u);
}
