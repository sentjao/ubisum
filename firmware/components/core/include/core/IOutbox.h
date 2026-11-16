#pragma once
#include "core/Interface.h"
#include "core/Outbox.h"

namespace ubisum {

// The outbox (spec "Outbox and delivery").
class IOutbox : Interface {
public:
    virtual ~IOutbox() = default;

    // Queues a message; the outbox adds time, number, position, battery.
    virtual void enqueue(const OutboxItem& item) = 0;

    // A communication session as soon as possible. Requests before the
    // session merge into one.
    virtual void requestSession() = 0;

    // Nothing waits to be sent: every item queued so far was acknowledged.
    virtual bool isEmpty() const = 0;
};

} // namespace ubisum
