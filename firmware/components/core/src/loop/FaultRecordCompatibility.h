#pragma once
#include "core/loop/FaultRecordData.h"

namespace ubisum {

// The fault record survives a rollback, and a value appended at the end of an
// enumeration keeps its format: a kept record may hold values of a newer
// image. This replaces each one this image does not know, so nothing later --
// the report writer's exhaustive switches above all -- meets an unknown value:
// - a row of an unknown kind or state is dropped and sets bit 31 (unknown
//   counts as urgent). Only a live row moves its faults to the overflow count:
//   a frozen row, or one in an unknown state, may already have been counted
//   by the server under its own number, and under a new one it would be
//   counted twice;
// - an enumeration or index detail out of range becomes kDetailNotSet; error
//   codes and numbers keep any value; unknown SnapshotPartial bits are cleared;
// - unknown degraded-mask bits move to bit 31.
// The caller holds the record's critical section and recomputes its CRC.
void normalizeStoredRecord(FaultRecordData& rec);

}  // namespace ubisum
