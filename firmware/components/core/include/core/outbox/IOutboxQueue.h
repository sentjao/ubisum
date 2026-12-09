#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include "core/outbox/OutboxEntry.h"
#include <cstddef>
#include <cstdint>
#include <span>

namespace ubisum {

// The outbox as the sending side sees it: what to send in which order, and
// what the server acknowledged. Which items are in the batch in flight is the
// session's own state, never the outbox's.
class IOutboxQueue : Interface {
public:
    virtual ~IOutboxQueue() = default;

    // The entries' indices in send order: by priority, then in creation
    // order. Answers how many were written into `order`.
    virtual size_t sendOrder(std::span<uint8_t> order) const = 0;

    virtual const OutboxEntry& entry(size_t index) const = 0;

    // The fault-report marker takes a new number at every batch build; 0
    // when there is no marker or no number can be issued.
    virtual ItemSeq renumberMarker() = 0;

    // Deletes exactly the entries with these numbers.
    virtual void acknowledge(std::span<const ItemSeq> seqs) = 0;

    // An item of priority high or above is waiting.
    virtual bool hasHighPriority() const = 0;

    // Whether the machine asked for a session since the last call. Any task.
    virtual bool takeSessionRequest() = 0;
};

} // namespace ubisum
