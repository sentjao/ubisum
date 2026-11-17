#pragma once
#include "core/Interface.h"
#include "core/Outbox.h"

namespace ubisum {

// The outbox (spec "Outbox and delivery").
class IOutbox : Interface {
public:
    virtual ~IOutbox() = default;

    // The number of the next item. The machine takes the numbers of a
    // transition's items when it decides it, before the snapshot: a new
    // incident's INCIDENT_START first -- its number is the incident's --
    // then the others in the order they are queued. Numbers are shared with
    // other tasks and never reused; gaps are normal.
    virtual ItemSeq takeSeq() = 0;

    // Queues a message with its number already taken; the outbox adds time,
    // position, battery.
    virtual void enqueue(const OutboxItem& item) = 0;

    // A communication session as soon as possible. Requests before the
    // session merge into one.
    virtual void requestSession() = 0;

    // Nothing waits to be sent: every item queued so far was acknowledged.
    virtual bool isEmpty() const = 0;
};

} // namespace ubisum
