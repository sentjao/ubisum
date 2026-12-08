// The budgets proved at build time, in both builds: the conservative maxima
// of nanopb's macros against the payload budgets.
#include "protocol/constants/ProtocolLimits.h"

namespace ubisum::constants {

// Splitting always progresses: the largest item fits a batch with the largest header.
static_assert(kBatchHeaderMax + kItemInBatchMax <= kBatchPayloadBudget);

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
