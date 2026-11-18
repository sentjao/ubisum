#pragma once
#include "core/loop/FaultKind.h"
#include "core/loop/OperationKind.h"
#include <cstddef>
#include <cstdint>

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

// The detail of a row whose detail this image does not know: after a rollback
// a row may name a value appended by a newer image. Used only for kinds whose
// detail is an enumeration or an index, none of which reaches this value; the
// report then carries the row without its detail. A kind whose detail is an
// error code or a number keeps any value (0xFFFF is ESP_FAIL there).
inline constexpr uint16_t kDetailNotSet = 0xFFFF;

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

// Lock the RTC layout: consumers on the board assume these sizes, and the CRC
// must cover every field before it (review-2 K13). A change here is a format
// change and must be made deliberately.
static_assert(sizeof(FaultRow) == 12, "FaultRow RTC layout changed: change kRecordMagic too");
static_assert(sizeof(FaultAccumulators) == 8, "FaultAccumulators RTC layout changed: change kRecordMagic too");
static_assert(sizeof(FaultRecordData) == 240, "FaultRecordData RTC layout changed: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, rows) == 12, "No hidden padding inside the CRC: change kRecordMagic too");
static_assert(offsetof(FaultRecordData, crc) == 236, "CRC must cover all fields before it: change kRecordMagic too");

} // namespace ubisum
