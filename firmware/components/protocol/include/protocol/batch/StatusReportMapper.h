#pragma once
#include "core/Outbox.h"
#include "protocol.pb.h"
#include "protocol/batch/KnownLocation.h"
#include "protocol/batch/Moment.h"
#include "protocol/batch/StatusFacts.h"

namespace ubisum::batch {

// The status report of HEARTBEAT, BATTERY_DEAD and HELLO: the machine's
// position from the outbox item, the rest from the facts taken with it.
class StatusReportMapper {
public:
    StatusReportMapper() = delete;

    // location may be null. The position block is written in INCIDENT only,
    // and only when an observation is known.
    static void fill(const OutboxItem& item, const StatusFacts& facts, const KnownLocation* location,
                     const Moment& created, ubisum_device_protocol_v1_StatusReport& report);

    // Answers whether any battery value was known.
    static bool fillBattery(const BatteryFacts& facts, ubisum_device_protocol_v1_Battery& battery);

private:
    static void fillIdentity(const DeviceIdentity& facts, ubisum_device_protocol_v1_Identity& identity);
    static bool fillRadio(const RadioFacts& facts, ubisum_device_protocol_v1_Radio& radio);
    static void fillOutbox(const OutboxFacts& facts, bool inIncident, ubisum_device_protocol_v1_OutboxStatus& outbox);
    static void fillCounters(const StatusFacts& facts, ubisum_device_protocol_v1_StatusReport& report);
};

} // namespace ubisum::batch
