// The budgets proved at build time, in both builds: the conservative maxima
// of nanopb's macros against the payload budgets.
#include "protocol/constants/ProtocolLimits.h"

namespace ubisum::constants {

// Splitting always progresses: the largest item fits a batch with the largest header.
static_assert(kBatchHeaderMax + kItemInBatchMax <= kBatchPayloadBudget);

// All outcomes of one reply leave in one batch: one per command of the reply,
// each at its largest, with the batch's header at its maximum.
static_assert(kBatchHeaderMax + kMaxCommandsPerReply * kOutcomeItemMax <= kBatchPayloadBudget);

// With them, an incident's INCIDENT_START and INCIDENT_CLOSED, which never go
// in different batches: the first batch after a reply holds all of it.
static_assert(kBatchHeaderMax + kMaxCommandsPerReply * kOutcomeItemMax +
                  itemInBatchMax(ubisum_device_protocol_v1_IncidentStart_size) +
                  itemInBatchMax(ubisum_device_protocol_v1_IncidentClosed_size) <=
              kBatchPayloadBudget);

// Every command fits a reply alone, with the reply's header at its maximum.
static_assert(kReplyHeaderMax + kCommandInReplyMax <= kReplyPayloadBudget);

// A full fault report can be acknowledged in one fault_ack: every row plus the
// accumulators' and the degraded set's own ids.
static_assert(pb_arraysize(ubisum_device_protocol_v1_FaultAck, fault_ids) >=
              pb_arraysize(ubisum_device_protocol_v1_FaultReport, rows) + 2);

// The reply's header holds the fault_ack at its maximum.
static_assert(kFaultAckInReplyMax < kReplyHeaderMax);

#if defined(ESP_PLATFORM)
// The device's layout: nanopb's packed_enum applied, one byte per place in the
// fault rows' snapshot field lists. MSVC ignores it on the host: the structs
// there are larger, the wire the same.
static_assert(sizeof(ubisum_device_protocol_v1_SnapshotField) == 1);
#endif

} // namespace ubisum::constants
