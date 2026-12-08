#pragma once
#include "core/IFaultBacklog.h"
#include "core/Types.h"
#include "core/outbox/IOutboxQueue.h"
#include "core/outbox/OutboxRecordData.h"
#include "protocol/batch/FaultReportFacts.h"
#include "protocol/batch/IBatchItems.h"
#include "protocol/batch/StatusFacts.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ubisum::session {

// The outbox's items in send order, as the batch writer takes them, and the
// numbers of those it wrote: the session's mark of the batch in flight. The
// fault-report marker's content is frozen in the fault record when the
// writer first looks at it. The loop task only.
class OutboxBatchItems : public batch::IBatchItems {
public:
    OutboxBatchItems(IOutboxQueue& outbox, IFaultBacklog& faults);

    // Before each batch: the send order, and the status facts every status
    // report of the batch carries. `fwVersion` goes into a fault report.
    void begin(const batch::StatusFacts& status, const char* fwVersion);

    bool peek(batch::ItemSource& source) override;
    void taken() override;
    void passedOver() override;

    // The items in the outbox when the batch began.
    size_t queued() const { return orderCount_; }

    // The numbers of the items written, in the order written.
    std::span<const ItemSeq> takenSeqs() const { return std::span(taken_.data(), takenCount_); }

private:
    const OutboxEntry& current() const { return outbox_.entry(order_[cursor_]); }
    const batch::FaultReportFacts* faultReportFor(const OutboxItem& item);

    IOutboxQueue&                          outbox_;
    IFaultBacklog&                         faults_;
    const batch::StatusFacts*              status_ = nullptr;
    std::array<uint8_t, kOutboxCapacity>   order_{};
    size_t                                 orderCount_ = 0;
    size_t                                 cursor_     = 0;
    std::array<ItemSeq, kOutboxCapacity>   taken_{};
    size_t                                 takenCount_ = 0;
    FaultReportSnapshot                    snapshot_;
    batch::FaultReportFacts                faultFacts_;
    bool                                   frozen_ = false;
};

} // namespace ubisum::session
