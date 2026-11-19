#pragma once
#include "CallJournal.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/TimerTableData.h"
#include "loop/FakeChipStartReasons.h"
#include "loop/FakeCrashCounterStore.h"
#include "loop/FakeLoopClock.h"
#include "loop/FakeRecordLifeCounter.h"
#include "services/FakeDiagnostics.h"
#include "services/FakeOutbox.h"
#include "services/FakeRetainedStore.h"
#include "services/FakeSnapshotStore.h"

namespace ubisum::fakes {

// What survives a life. Members in declaration order: the journal first.
struct World {
    CallJournal       journal;
    FakeLoopClock     clock;
    // NVS: survives everything. The binding service's flag: a binding kept.
    FakeSnapshotStore nvs{journal};
    bool              bound = false;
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

} // namespace ubisum::fakes
