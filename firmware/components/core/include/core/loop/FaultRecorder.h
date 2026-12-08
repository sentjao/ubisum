#pragma once
#include "core/IFaultBacklog.h"
#include "core/ResetReason.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/FaultKind.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"
#include "core/loop/IRandomSource.h"
#include "core/loop/IRecordLifeCounter.h"
#include "core/loop/OperationKind.h"
#include "core/loop/StartFacts.h"
#include "core/loop/ports/IFaultEvents.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum {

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
    //
    // A kept record may hold values of a newer image after a rollback (a
    // value appended at the end keeps the format): each one this image does
    // not know is replaced here, so nothing later meets an unknown value.
    //
    // The breadcrumb's magic includes the running image's fingerprint, so
    // only a breadcrumb this image wrote is read: after a hang -- a watchdog
    // or a panic reset -- it is kept for breadcrumbAtReset(); it is cleared in
    // any case.
    void initialize(const StartFacts& facts);

    // Where the loop was when the device hung, as initialize() found it;
    // nothing when the start was not a hang or the breadcrumb was not this
    // image's.
    std::optional<BreadcrumbAtReset> breadcrumbAtReset() const { return crumbAtReset_; }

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
    void markReported(uint32_t recordId, std::span<const uint32_t> faultIds) override;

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

    // The breadcrumb's magic for one image: the format XOR the first four
    // bytes of the image's fingerprint.
    static uint32_t crumbMagicFor(const ImageFingerprint& image);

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
    void readBreadcrumb(ResetReason reason);

    FaultRow* findLiveRow(FaultKind kind, uint16_t detail);
    FaultRow* findFreeRow();
    // The newest live row of an ordinary (not degrading) kind: the one a
    // degrading fault may take over when the table is full (Ch3 11.6).
    FaultRow* findNewestLiveOrdinaryRow();
    void fillNewRow(FaultRow& row, FaultKind kind, uint16_t detail);
    // True when it set a degraded bit that was not there: a new fact the
    // machine must hear of.
    bool countOverflow(FaultKind kind, uint16_t detail, uint16_t faults);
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
    uint32_t            crumbMagic_ = kCrumbMagic;
    std::optional<BreadcrumbAtReset> crumbAtReset_;
};

} // namespace ubisum
