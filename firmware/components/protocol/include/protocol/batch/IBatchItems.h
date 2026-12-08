#pragma once
#include "core/Interface.h"
#include "protocol/batch/ItemSource.h"

namespace ubisum::batch {

// The items of one batch, in the order they go: the outbox's selection. The
// writer looks at the next item, then says what became of it; an item it
// neither took nor passed over stays first for the next batch.
class IBatchItems : Interface {
public:
    virtual ~IBatchItems() = default;

    // The next item, or false when none is left.
    virtual bool peek(ItemSource& source) = 0;

    // The item last peeked is in the batch.
    virtual void taken() = 0;

    // The item last peeked cannot be written (its source lacks what its type
    // needs, e.g. a fault report with nothing to report): it is passed over.
    virtual void passedOver() = 0;
};

} // namespace ubisum::batch
