#include "protocol/session/OutboxBatchItems.h"

namespace ubisum::session {

OutboxBatchItems::OutboxBatchItems(IOutboxQueue& outbox, IFaultBacklog& faults) : outbox_(outbox), faults_(faults) {}

void OutboxBatchItems::begin(const batch::StatusFacts& status, const char* fwVersion)
{
    status_     = &status;
    orderCount_ = outbox_.sendOrder(order_);
    cursor_     = 0;
    takenCount_ = 0;
    frozen_     = false;
    faultFacts_ = batch::FaultReportFacts{};
    faultFacts_.fwVersion = fwVersion;
}

bool OutboxBatchItems::peek(batch::ItemSource& source)
{
    if (cursor_ >= orderCount_)
        return false;
    const OutboxEntry& entry = current();
    source = batch::ItemSource{};
    source.item                  = &entry.item;
    source.created.bootEpoch     = entry.createdEpoch;
    source.created.monotonicUs   = entry.createdUs;
    if (entry.hasUtc)
    {
        source.created.utc = UtcTime{entry.createdUnixS, entry.syncAgeS};
    }
    source.status      = status_;
    source.faultReport = faultReportFor(entry.item);
    return true;
}

void OutboxBatchItems::taken()
{
    taken_[takenCount_++] = current().item.seq;
    ++cursor_;
}

void OutboxBatchItems::passedOver() { ++cursor_; }

// The marker's content: frozen once a batch, with the machine's position as
// the marker's item carries it.
const batch::FaultReportFacts* OutboxBatchItems::faultReportFor(const OutboxItem& item)
{
    if (item.type != MessageType::FaultReport)
        return nullptr;
    if (!frozen_)
    {
        snapshot_ = faults_.freezeForReport();
        frozen_   = true;
    }
    faultFacts_.snapshot  = &snapshot_;
    faultFacts_.state     = item.state;
    faultFacts_.movement  = item.movement;
    faultFacts_.powerMode = item.powerMode;
    return &faultFacts_;
}

} // namespace ubisum::session
