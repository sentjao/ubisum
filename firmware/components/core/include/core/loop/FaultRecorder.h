#pragma once
#include "core/IFaultBacklog.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/FaultKind.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"
#include "core/loop/IRecordLifeCounter.h"
#include "core/loop/OperationKind.h"
#include "core/loop/IWakeSignal.h"
#include <atomic>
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

// Values that are not rows: the overflow (faults that found no row) and the
// health counters (nothing broke, the server needs them to tell a weak board
// from our bug). The record keeps two sets: "live" collects, "frozen" is what
// a report carried and waits for the ack (Ch3 11.3, 11.7). The frozen set is
// handled like a row (spec change log 4.14): it gets a faultId when it is
// frozen, never changes until the server acknowledges that id, and goes again
// unchanged with the same id -- so the server counts it once, and a late ack
// of an older report cannot clear it.
struct FaultAccumulators {
    // A protection-degrading fault that found no row: one bit per OperationKind
    // of a ServiceDegraded, bit 31 for any other degrading kind (SafeMode), so
    // the server still learns which services gave up (Ch3 11.6).
    uint32_t overflowDegraded  = 0;
    uint16_t overflowCount     = 0;   // Faults that found no row, saturated.
    uint16_t maxGuardLateMs    = 0;   // The latest guard warning after a deadline (P8), saturated.
    uint16_t ripenedUnnotified = 0;   // Alarm found an entry ripened, not laid out (P3), saturated.
    uint8_t  reserved[2] = {};
};

inline constexpr uint32_t kOtherDegradingOverflowBit = 1u << 31;
static_assert(kOperationKindCount < 31, "overflowDegraded: one bit per OperationKind, bit 31 reserved");

// recordId when the life counter could not be read (decision 4.13): the rows
// are still recorded and reported, the server sees that the life is unknown.
inline constexpr uint32_t kUnknownRecordId = 0;

struct FaultRecordData {
    uint32_t          magic       = 0;
    uint32_t          recordId    = kUnknownRecordId;  // The life of this record (IRecordLifeCounter).
    uint32_t          nextFaultId = 1;                 // faultId of the next new row; 0 is never used.
    FaultRow          rows[kFaultRowCount] = {};
    FaultAccumulators live;
    FaultAccumulators frozen;
    uint32_t          frozenId = 0;   // faultId of the frozen set; 0: no frozen set.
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
static_assert(sizeof(FaultAccumulators) == 12, "FaultAccumulators RTC layout changed: change kRecordMagic too");
static_assert(sizeof(FaultRecordData) == 236, "FaultRecordData RTC layout changed: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, rows) == 12, "No hidden padding inside the CRC: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, crc) == 232, "CRC must cover all fields before it: change kRecordMagic too");
static_assert(sizeof(Breadcrumb) == 16, "Breadcrumb RTC layout changed");

// What a report carries, copied out in one step under the recorder's critical
// section (Ch3 11.3): every frozen row -- the new ones and those still waiting
// for an ack -- and the frozen accumulators. Encoding and sending happen after.
struct FaultReportSnapshot {
    uint32_t          recordId = kUnknownRecordId;
    uint8_t           rowCount = 0;
    FaultRow          rows[kFaultRowCount] = {};  // The first rowCount are used.
    uint32_t          accumulatorsId = 0;         // 0: the report carries no accumulators.
    FaultAccumulators accumulators;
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
                  IWakeSignal& wake, IRecordLifeCounter& lives);

    // At the top of app_main, before CrashGuard and every other fault source.
    // A valid record keeps its life (reset, deep sleep); an empty or corrupt
    // one starts a new life with the next number from the life counter. The
    // counter writes flash, so it is never called inside the critical section.
    void initialize();

    // Writes a fault, fast and without waiting. The row+CRC change is inside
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

    // Reads the breadcrumb at start-up, only after a hang -- a watchdog or a
    // panic reset (isHangReset() in StartFacts.h) -- and clears it in any case
    // (G7). The recorder takes the answer, not the reset reason: the machine
    // and the loop each have a ResetReason of their own (finding N2, A2b-2),
    // and this header is included next to both.
    std::optional<BreadcrumbAtReset> takeBreadcrumb(bool hangReset);

    // The sending side, when it builds a report: freezes the live rows -- and
    // the live accumulators if no frozen set waits for its ack -- and copies
    // everything frozen out (Ch3 11.3; 4.14). Frozen means "taken into a
    // report", not "delivered": after a reset in the middle of a session the
    // same rows and the same set go again, unchanged.
    FaultReportSnapshot freezeForReport();

    // The server's ack (faultAck { recordId, faultIds[] }): removes the frozen
    // rows it names, and the frozen accumulators if it names their id. An ack
    // for another life and ids it does not know are ignored, so repeats and
    // partial acks are harmless (Ch3 11.4; 4.14).
    void markReported(uint32_t recordId, std::span<const uint32_t> faultIds);

    // There is something to report: any row, frozen ones included, or an
    // overflow, live or frozen and unacknowledged (Ch3 11.5; 4.14). The health
    // counters alone do not start a report -- they travel along. The report
    // timer, the entry rule and the sessions that take the rows along ask this.
    bool hasOutstandingRows() const override;

    // A protection-degrading fault arrived that no report has carried yet: a
    // live degrading row or a live degrading overflow bit (Ch3 10.4, 11.5). A
    // frozen degrading row awaiting its ack does not count, so it cannot make
    // every later ordinary fault urgent.
    bool hasNewDegradingRows() const override;

    // Format magics (I7). A2b: summary rows with ids, recordId, live and frozen
    // accumulators with their own id -- a new record magic. The breadcrumb's
    // format did not change.
    static constexpr uint32_t kRecordMagic = 0x55B1C0F2u;
    static constexpr uint32_t kCrumbMagic  = 0x55B1CB05u;

private:
    static uint32_t recordCrc(const FaultRecordData& d);
    static uint32_t crumbCrc(const Breadcrumb& c);
    bool isRecordValid() const;
    void startLife(uint32_t recordId);
    // The record went bad after initialize() without a reset (open question 4
    // of the spec change log): starts over as an unknown life, so its rows can
    // never be mistaken for rows of the life the server already knows.
    void restartCorruptRecord();

    FaultRow* findLiveRow(FaultKind kind, uint16_t detail);
    FaultRow* findFreeRow();
    // The newest live row of an ordinary (not degrading) kind: the one a
    // degrading fault may take over when the table is full (Ch3 11.6).
    FaultRow* findNewestLiveOrdinaryRow();
    void fillNewRow(FaultRow& row, FaultKind kind, uint16_t detail);
    void countOverflow(FaultKind kind, uint16_t detail, uint16_t faults);
    // Moves the live accumulators into the frozen set under a new id, if no
    // frozen set waits for its ack and there is anything to move.
    void freezeAccumulators();

    FaultRecordData&    rec_;
    Breadcrumb&         crumb_;
    ICriticalSection&   cs_;
    IWakeSignal&        wake_;
    IRecordLifeCounter& lives_;
    std::atomic<bool>   pending_{false};
};

} // namespace ubisum
