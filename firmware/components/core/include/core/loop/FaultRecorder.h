#pragma once
#include "core/IClock.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/FaultKind.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"
#include "core/loop/OperationKind.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/StartFacts.h"
#include <atomic>
#include <cstdint>
#include <optional>

namespace ubisum {

// Two structures in RTC-no-init memory, each with its own magic and CRC, so
// they survive a panic / watchdog and are detectably empty after a power loss
// (decision F11, G7). They are the owner's storage; FaultRecorder operates on
// references to them, which lets the host inject plain memory.
//
// The magic is the FORMAT version (decision I7): the structures survive even
// esp_restart() after an OTA, so a new firmware reads bytes the old one wrote.
// A size change breaks the CRC, but "same size, other meaning" (an enumeration
// renumbered) does not -- so ANY change of layout or of the meaning of stored
// values gets a new magic, and a record with a foreign magic reads as empty.
struct FaultRecordData {
    uint32_t  magic = 0;
    uint16_t  counts[kFaultKindCount] = {};
    // Per operation kind: how many OperationTimeout of each. The first fault's
    // detail names only one; a board whose motion bus hangs every day shows here
    // (review-3: the server tells a weak board from our bug).
    uint16_t  timeoutCounts[kOperationKindCount] = {};
    uint16_t  maxGuardLateMs = 0;      // The latest guard warning after a deadline (P8), saturated.
    uint16_t  ripenedUnnotified = 0;   // Alarm found an entry ripened, not laid out (P3), saturated.
    uint16_t  firstDetail = 0;   // I8: per-kind layout (spec 12.6); before the bytes, so no growth.
    FaultKind firstKind   = FaultKind::SourceLimit;
    bool      hasUnreported = false;
    uint8_t   reserved[2] = {};  // Explicit: no hidden padding inside the CRC.
    // Moments by the monotonic clock: valid only within one life (decision G8).
    uint64_t  firstUs      = 0;
    uint64_t  lastReportUs = 0;
    uint32_t  crc = 0;
};

// "Currently handling event X in position Y", written ahead of each handle()
// so that after a watchdog reset the report can say where it hung (G7).
struct Breadcrumb {
    uint32_t magic = 0;
    uint16_t eventType = 0;
    uint8_t  state = 0, movement = 0, power = 0;
    bool     active = false;
    uint32_t crc = 0;
};

// Lock the RTC layout: consumers on the board assume these sizes, and the CRC
// must cover every field before it (review-2 K13). A change here is a format
// change and must be made deliberately.
static_assert(sizeof(FaultRecordData) == 88, "FaultRecordData RTC layout changed: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, firstUs) == 64, "No hidden padding inside the CRC: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, crc) == 80, "CRC must cover all fields before it: change kRecordMagic too");
static_assert(sizeof(Breadcrumb) == 16, "Breadcrumb RTC layout changed");

// What the start-up assembly produced from the two structures (G7, G8).
struct StartupFaultReport {
    bool      hasReport = false;   // There is an unreported fault to send.
    bool      dueNow    = false;   // Send at once (reset path) vs in 1 h (same life).
    FaultKind firstKind = FaultKind::SourceLimit;
    uint16_t  firstDetail = 0;
    bool      hasBreadcrumb = false;
    uint16_t  crumbEventType = 0;
    uint8_t   crumbState = 0, crumbMovement = 0, crumbPower = 0;
    uint16_t  counts[kFaultKindCount] = {};
    uint16_t  timeoutCounts[kOperationKindCount] = {};
    uint16_t  maxGuardLateMs = 0;
    uint16_t  ripenedUnnotified = 0;
};

// Records program faults and the per-handle breadcrumb (decision Р3, F11, G7,
// G8, H6). record() may be called from any task; beginHandling/endHandling
// only from the loop task.
class FaultRecorder : public IFaultSink, public IHealthCounters, public IBreadcrumb {
public:
    FaultRecorder(FaultRecordData& record, Breadcrumb& crumb,
                  ICriticalSection& cs, IClock& clock, IWakeSignal& wake);

    // Writes a fault, fast and without waiting. The field+CRC change is inside
    // the critical section; the fault port's flag is a plain atomic set after
    // it, then the loop is rung (decision H6, I1). Callers from a port call this
    // outside the port lock (spec 9.2).
    void record(FaultKind kind, uint16_t detail) override;

    // IHealthCounters: in the same record and section, without the doorbell --
    // nothing broke, they travel with the next report.
    void noteGuardLateness(uint64_t lateUs) override;
    void noteRipenedUnnotified() override;

    // Breadcrumb, written ahead of handle() and cleared after (loop task only).
    void beginHandling(EventType eventType, State state, Movement movement, PowerMode power) override;
    void endHandling() override;

    // The fault port's flag: set by record(). FaultRecorded joins the ports'
    // walk when part II adds that EventType (spec 18).
    bool isPending() const { return pending_.load(std::memory_order_acquire); }
    void clearPending() { pending_.store(false, std::memory_order_release); }

    // Validates both structures at start-up and builds the report (G7, G8).
    // Reads the breadcrumb only for a panic / watchdog reset, then clears it.
    // On a reset path an unreported report is due now; otherwise in 1 h.
    StartupFaultReport takeReport(StartKind kind, ResetReason reason);

    // The report was sent: zero the per-report counters, clear hasUnreported,
    // and stamp lastReportUs (spec 12.6 "after sending"). Without this the
    // "not more often than faultReportMinIntervalH" rule has nothing to rest on
    // (review-2 K9).
    void markReported(uint64_t nowUs);

    // Format magics (I7). Draft 6 changed FaultKind and widened firstDetail;
    // review-3 added the per-kind timeouts and the health counters: new record
    // magic. The breadcrumb's format did not change.
    static constexpr uint32_t kRecordMagic = 0x55B1C0E7u;
    static constexpr uint32_t kCrumbMagic  = 0x55B1CB05u;

private:
    static uint32_t recordCrc(const FaultRecordData& d);
    static uint32_t crumbCrc(const Breadcrumb& c);
    void ensureRecordValid();

    FaultRecordData&  rec_;
    Breadcrumb&       crumb_;
    ICriticalSection& cs_;
    IClock&           clock_;
    IWakeSignal&      wake_;
    std::atomic<bool> pending_{false};
};

} // namespace ubisum
