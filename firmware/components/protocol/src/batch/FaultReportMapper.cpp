#include "protocol/batch/FaultReportMapper.h"
#include "core/Event.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/OperationKind.h"
#include "protocol/batch/TextField.h"
#include "protocol/mapping/EventTypeMapper.h"
#include "protocol/mapping/FaultDetailMapper.h"
#include "protocol/mapping/FaultKindMapper.h"
#include "protocol/mapping/MachineStateMapper.h"
#include "protocol/mapping/MovementMapper.h"
#include "protocol/mapping/OperationKindMapper.h"
#include "protocol/mapping/PowerModeMapper.h"
#include <cstddef>

namespace ubisum::batch {

using namespace ubisum::mapping;

static_assert(kFaultRowCount <= pb_arraysize(ubisum_device_protocol_v1_FaultReport, rows),
              "every row of the fault record fits the report");
static_assert(kOperationKindCount <= pb_arraysize(ubisum_device_protocol_v1_DegradedServices, services),
              "every service fits the degraded set");

bool FaultReportMapper::fill(const FaultReportFacts& facts, ubisum_device_protocol_v1_FaultReport& report)
{
    if (facts.snapshot == nullptr)
        return false;
    const FaultReportSnapshot& snapshot = *facts.snapshot;

    report.has_record_id = true;
    report.record_id = snapshot.recordId;
    fillRows(snapshot, report);

    if (snapshot.accumulatorsId != 0)
    {
        report.has_accumulators = true;
        report.accumulators.has_fault_id = true;
        report.accumulators.fault_id = snapshot.accumulatorsId;
        report.accumulators.has_overflow_count = true;
        report.accumulators.overflow_count = snapshot.accumulators.overflowCount;
        report.accumulators.has_max_guard_late_ms = true;
        report.accumulators.max_guard_late_ms = snapshot.accumulators.maxGuardLateMs;
    }
    if (snapshot.degradedMaskId != 0)
    {
        report.has_degraded = true;
        fillDegraded(snapshot, report.degraded);
    }
    if (facts.breadcrumb)
        fillBreadcrumb(*facts.breadcrumb, report);

    report.has_state = true;
    report.state = MachineStateMapper::toWire(facts.state);
    report.has_movement = true;
    report.movement = MovementMapper::toWire(facts.movement);
    report.has_power_mode = true;
    report.power_mode = PowerModeMapper::toWire(facts.powerMode);
    report.has_fw_version = TextField::copy(facts.fwVersion, report.fw_version);

    return report.rows_count > 0 || report.has_accumulators || report.has_degraded;
}

void FaultReportMapper::fillRows(const FaultReportSnapshot& snapshot, ubisum_device_protocol_v1_FaultReport& report)
{
    report.rows_count = 0;
    const size_t rowCount = snapshot.rowCount < kFaultRowCount ? snapshot.rowCount : kFaultRowCount;
    for (size_t index = 0; index < rowCount; ++index)
    {
        const FaultRow& from = snapshot.rows[index];
        if (static_cast<size_t>(from.kind) >= kFaultKindCount)
            continue;
        ubisum_device_protocol_v1_FaultRow& to = report.rows[report.rows_count];
        to = ubisum_device_protocol_v1_FaultRow_init_zero;
        to.has_fault_id = true;
        to.fault_id = from.faultId;
        to.has_kind = true;
        to.kind = FaultKindMapper::toWire(from.kind);
        to.has_count = true;
        to.count = from.count;
        FaultDetailMapper::fill(from.kind, from.detail, to);
        ++report.rows_count;
    }
}

// One bit per OperationKind that gave up without a row; bit 31 for any other
// degrading kind (SafeMode).
void FaultReportMapper::fillDegraded(const FaultReportSnapshot& snapshot, ubisum_device_protocol_v1_DegradedServices& degraded)
{
    degraded.has_fault_id = true;
    degraded.fault_id = snapshot.degradedMaskId;
    degraded.services_count = 0;
    for (size_t bit = 0; bit < kOperationKindCount; ++bit)
    {
        if ((snapshot.degradedMask & (1u << bit)) == 0)
            continue;
        degraded.services[degraded.services_count] = OperationKindMapper::toWire(static_cast<OperationKind>(bit));
        ++degraded.services_count;
    }
    degraded.has_other_degrading = true;
    degraded.other_degrading = (snapshot.degradedMask & kOtherDegradingOverflowBit) != 0;
}

// The crumb keeps raw numbers. It is written only when each of the four
// names a value of this image: a breadcrumb needs all four, and a crumb from
// another image must never name the wrong value.
void FaultReportMapper::fillBreadcrumb(const BreadcrumbAtReset& crumb, ubisum_device_protocol_v1_FaultReport& report)
{
    if (crumb.eventType >= kEventTypeCount || crumb.state >= kStates || crumb.movement >= kMovements ||
        crumb.power >= kPowerModes)
        return;
    report.has_breadcrumb = true;
    ubisum_device_protocol_v1_Breadcrumb& to = report.breadcrumb;
    to.has_event_type = true;
    to.event_type = EventTypeMapper::toWire(static_cast<EventType>(crumb.eventType));
    to.has_state = true;
    to.state = MachineStateMapper::toWire(static_cast<State>(crumb.state));
    to.has_movement = true;
    to.movement = MovementMapper::toWire(static_cast<Movement>(crumb.movement));
    to.has_power_mode = true;
    to.power_mode = PowerModeMapper::toWire(static_cast<PowerMode>(crumb.power));
}

} // namespace ubisum::batch
