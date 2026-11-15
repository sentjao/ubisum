#pragma once
#include "core/IFaultBacklog.h"
#include "core/ResetReason.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/FaultKind.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"
#include "core/loop/IRandomSource.h"
#include "core/loop/IRecordLifeCounter.h"
#include "core/loop/ISourcePorts.h"
#include "core/loop/OperationKind.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum {

// The fault record keeps faults as summary rows "kind + detail + how many",
// each with its own faultId, so the server can tell which service failed and
// count every fault exactly once (spec change Ch3 11; A2b). Two structures in
// RTC-no-init memory, each with its own magic and CRC: they survive a panic, a
// watchdog reset and deep sleep, and read as empty after a power loss
// (decision F11, G7). They are the owner's storage; FaultRecorder works on
// references to them, which lets the host inject plain memory.
//
// The magic is the FORMAT version (decision I7): the structures survive even
// esp_restart() after an OTA, so a new firmware reads bytes the old one wrote.
// A size change breaks the CRC, but "same size, other meaning" (an enumeration
// renumbered) does not -- so ANY change of layout or of the meaning of stored
// values gets a new magic, and a record with a foreign magic reads as empty.

inline constexpr size_t kFaultRowCount = 16;  // K: revisit with fleet data (Ch3 17).

enum class FaultRowState : uint8_t {
    Free,    // Holds nothing.
    Live,    // Collects faults of its kind + detail; not yet in any report.
    Frozen,  // Taken into a report and waits for the server's ack; never grows again.
};

struct FaultRow {
    // One id per summary row (kind + detail); count says how many faults it
    // holds. Never reused within one life of the record. The server keys rows
    // by (device, recordId, faultId).
    uint32_t      faultId = 0;
    FaultKind     kind    = FaultKind::SourceLimit;
    FaultRowState state   = FaultRowState::Free;
    uint16_t      detail  = 0;   // Laid out per kind (spec 12.6, decision I8).
    uint16_t      count   = 0;   // Saturated at 0xFFFF.
    uint8_t       reserved[2] = {};  // Explicit: no hidden padding inside the CRC.
};

// Counts that are not rows: the overflow (faults that found no row) and the
// health counters (nothing broke, the server needs them to tell a weak board
// from our bug). The record keeps two sets: "live" collects, "frozen" is what
// a report carried and waits for the ack (Ch3 11.3, 11.7). The frozen set is
// handled like a row (spec change log 4.14): it gets a faultId when it is
// frozen, never changes until the server acknowledges that id, and goes again
// unchanged with the same id -- so the server counts it once, and a late ack
// of an older report cannot clear it. Counts may wait for the ack; which
// services gave up may not -- that is the degraded mask, kept apart (R6-1).
struct FaultAccumulators {
    uint16_t overflowCount     = 0;   // Faults that found no row, saturated.
    uint16_t maxGuardLateMs    = 0;   // The latest guard warning after a deadline (P8), saturated.
    uint8_t  reserved[4] = {};
};

// The degraded mask: a protection-degrading fault that found no row sets one
// bit per OperationKind of a ServiceDegraded, bit 31 for any other degrading
// kind (SafeMode), so the server still learns which services gave up (Ch3
// 11.6). It is a set, not a count: sending a bit again is harmless, so it does
// not wait behind an unacknowledged report (A2b review, R6-1).
inline constexpr uint32_t kOtherDegradingOverflowBit = 1u << 31;
static_assert(kOperationKindCount < 31, "degraded mask: one bit per OperationKind, bit 31 reserved");

// recordId: lives numbered by the counter in NVS stay below this bit; an
// UNKNOWN life -- the counter could not be read (decision 4.13), or the record
// went bad in the middle of a life -- takes a random number with this bit set
// (A2b review, R6-2). Two unknown lives can then not share ids, and the server
// sees a board whose flash or memory fails.
inline constexpr uint32_t kUnknownLifeBit = 1u << 31;

constexpr bool isUnknownLife(uint32_t recordId) {
    return (recordId & kUnknownLifeBit) != 0;
}

struct FaultRecordData {
    uint32_t          magic       = 0;
    uint32_t          recordId    = 0;   // The life of this record (IRecordLifeCounter, or unknown).
    uint32_t          nextFaultId = 1;   // faultId of the next new row; 0 is never used.
    FaultRow          rows[kFaultRowCount] = {};
    FaultAccumulators live;
    FaultAccumulators frozen;
    uint32_t          frozenId = 0;          // faultId of the frozen set; 0: no frozen set.
    uint32_t          newDegradedMask = 0;   // Bits no report has carried yet.
    uint32_t          sentDegradedMask = 0;  // Bits sent and not acknowledged.
    uint32_t          sentDegradedId = 0;    // faultId of the sent mask; new each time it grows.
    uint32_t          crc = 0;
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
static_assert(sizeof(FaultRow) == 12, "FaultRow RTC layout changed: change kRecordMagic too");
static_assert(sizeof(FaultAccumulators) == 8, "FaultAccumulators RTC layout changed: change kRecordMagic too");
static_assert(sizeof(FaultRecordData) == 240, "FaultRecordData RTC layout changed: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, rows) == 12, "No hidden padding inside the CRC: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, crc) == 236, "CRC must cover all fields before it: change kRecordMagic too");
static_assert(sizeof(Breadcrumb) == 16, "Breadcrumb RTC layout changed");

// What a report carries, copied out in one step under the recorder's critical
// section (Ch3 11.3): every frozen row -- the new ones and those still waiting
// for an ack -- and the frozen accumulators. Encoding and sending happen after.
struct FaultReportSnapshot {
    uint32_t          recordId = 0;
    uint8_t           rowCount = 0;
    FaultRow          rows[kFaultRowCount] = {};  // The first rowCount are used.
    uint32_t          accumulatorsId = 0;         // 0: the report carries no accumulators.
    FaultAccumulators accumulators;
    uint32_t          degradedMaskId = 0;         // 0: no service gave up without a row.
    uint32_t          degradedMask = 0;           // Every such service not yet acknowledged.
};

// Where the loop was when a watchdog or a panic reset the device (G7).
struct BreadcrumbAtReset {
    uint16_t eventType = 0;
    uint8_t  state = 0, movement = 0, power = 0;
};

// Records program faults, the health counters and the per-handle breadcrumb
// (decision Р3, F11, G7, G8, H6; spec change Ch3 11). record() and the health
// counters may be called from any task; the breadcrumb only from the loop
// task; initialize() once at start-up before any fault source runs.
class FaultRecorder : public IFaultSink, public IHealthCounters, public IBreadcrumb, public IFaultBacklog {
public:
    FaultRecorder(FaultRecordData& record, Breadcrumb& crumb, ICriticalSection& cs,
                  IFaultEvents& events, IRecordLifeCounter& lives, IRandomSource& random);

    // At the top of app_main, before CrashGuard and every other fault source.
    // A valid record keeps its life (reset, deep sleep); an empty or corrupt
    // one starts a new life with the next number from the life counter -- or
    // an unknown life if the counter fails. The counter writes flash, so it is
    // never called inside the critical section.
    void initialize();

    // Writes a fault, fast and without waiting. The row+CRC change is inside
    // the critical section; after it the fault port is told -- an atomic flag
    // and the doorbell, no lock. Callers from a port call this outside the
    // port lock.
    void record(FaultKind kind, uint16_t detail) override;

    // IHealthCounters: in the same record and section, without the doorbell --
    // nothing broke, they travel with the next report.
    void noteGuardLateness(uint64_t lateUs) override;

    // Breadcrumb, written ahead of handle() and cleared after (loop task only).
    void beginHandling(EventType eventType, State state, Movement movement, PowerMode power) override;
    void endHandling() override;

    // On the deep-sleep wake path, once, after the objects are built and
    // before the loop: an urgent fault that no report has carried yet is told
    // to the fault port again. A fault recorded between the decision to sleep
    // and the sleep lost the port's flag with RAM; without this the machine
    // would not know of it until the next session, hours later. Ordinary
    // faults wait for that session; after a reset the rows go with HELLO.
    void announceUrgentFaultLostInSleep();

    // Reads the breadcrumb at start-up, only after a hang -- a watchdog or a
    // panic reset (isHangReset()) -- and clears it in any case (G7).
    std::optional<BreadcrumbAtReset> takeBreadcrumb(ResetReason reason);

    // The sending side, when it builds a report: freezes the live rows, the
    // live counts if no frozen set waits for its ack, and adds the new
    // degraded bits to the sent mask; then copies everything out (Ch3 11.3;
    // 4.14; R6-1). Frozen means "taken into a report", not "delivered": after
    // a reset in the middle of a session the same rows and the same set go
    // again, unchanged.
    FaultReportSnapshot freezeForReport();

    // The server's ack (faultAck { recordId, faultIds[] }): removes the frozen
    // rows it names, the frozen counts if it names their id, the sent degraded
    // mask if it names its latest id. An ack for another life and ids it does
    // not know are ignored, so repeats and partial acks are harmless (Ch3
    // 11.4; 4.14; R6-1).
    void markReported(uint32_t recordId, std::span<const uint32_t> faultIds);

    // There is something to report: any row, frozen ones included, an
    // overflow count, live or frozen and unacknowledged, or a degraded bit,
    // new or sent and unacknowledged (Ch3 11.5; 4.14; R6-1). The health
    // counters alone do not start a report -- they travel along. The report
    // timer, the entry rule and the sessions that take the rows along ask this.
    bool hasOutstandingRows() const override;

    // A protection-degrading fault arrived that no report has carried yet: a
    // live degrading row or a new degraded bit (Ch3 10.4, 11.5). A frozen
    // degrading row or a sent bit awaiting its ack does not count, so it cannot
    // make every later ordinary fault urgent.
    bool hasNewDegradingRows() const override;

    // Format magics: a magic names the byte layout, so a record written by
    // another firmware reads as foreign and starts a new life. Summary rows
    // with ids, recordId, live and frozen counts with their own id, the
    // degraded mask apart -- a new record magic. The health counter of early alarms is gone with the alarm;
    // its two bytes are reserved now -- a new record magic again. Removed
    // operation kinds renumber the rows' details, and a removed event type
    // renumbers the breadcrumb's event: a new magic for both.
    static constexpr uint32_t kRecordMagic = 0x55B1C0F5u;
    static constexpr uint32_t kCrumbMagic  = 0x55B1CB06u;

private:
    static uint32_t recordCrc(const FaultRecordData& d);
    static uint32_t crumbCrc(const Breadcrumb& c);
    bool isRecordValid() const;
    void startLife(uint32_t recordId);
    // A random number with kUnknownLifeBit set (R6-2).
    uint32_t unknownLifeId();
    // The record went bad after initialize() without a reset (open question 4
    // of the spec change log): starts over as an unknown life, so its rows can
    // never be mistaken for rows of another life.
    void restartCorruptRecord();

    FaultRow* findLiveRow(FaultKind kind, uint16_t detail);
    FaultRow* findFreeRow();
    // The newest live row of an ordinary (not degrading) kind: the one a
    // degrading fault may take over when the table is full (Ch3 11.6).
    FaultRow* findNewestLiveOrdinaryRow();
    void fillNewRow(FaultRow& row, FaultKind kind, uint16_t detail);
    void countOverflow(FaultKind kind, uint16_t detail, uint16_t faults);
    // Moves the live counts into the frozen set under a new id, if no frozen
    // set waits for its ack and there is anything to move.
    void freezeAccumulators();
    // Adds the new degraded bits to the sent mask; a mask that grew gets a new
    // id, so a late ack of the smaller one cannot clear it (R6-1).
    void sendNewDegradedBits();

    FaultRecordData&    rec_;
    Breadcrumb&         crumb_;
    ICriticalSection&   cs_;
    IFaultEvents&       events_;
    IRecordLifeCounter& lives_;
    IRandomSource&      random_;
};

} // namespace ubisum
