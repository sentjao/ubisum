// Temporary: removed when the sending side lands (spec "Commands and protocol").
#pragma once
#include "core/ILog.h"
#include "core/IOutbox.h"
#include "core/Outbox.h"
#include "core/ResetReason.h"
#include "core/Types.h"

namespace ubisum {

// What would be sent, in the log.
class OutboxStub : public IOutbox {
public:
    explicit OutboxStub(ILog& log) : log_(log) {}

    // From 1 at every start: nothing leaves the device yet, and the outbox
    // that keeps the numbers unique for ever does not exist yet.
    ItemSeq takeSeq() override { return ++lastSeq_; }

    void enqueue(const OutboxItem& item) override
    {
        if (item.type != MessageType::Hello)
        {
            log_.info(kTag, "would send %s in %s/%s", messageName(item.type), stateName(item.state),
                      movementName(item.movement));
            return;
        }
        if (item.helloReason == HelloReason::Reset)
        {
            log_.info(kTag, "would send Hello (%s, %s) in %s/%s", helloReasonName(item.helloReason),
                      resetReasonName(item.resetReason), stateName(item.state), movementName(item.movement));
            return;
        }
        log_.info(kTag, "would send Hello (%s) in %s/%s", helloReasonName(item.helloReason), stateName(item.state),
                  movementName(item.movement));
    }
    void requestSession() override { log_.info(kTag, "would open a session"); }
    // Nothing is kept, so nothing waits.
    bool isEmpty() const override { return true; }

private:
    static constexpr const char* kTag = "outbox";
    ILog& log_;
    ItemSeq lastSeq_ = 0;
};

} // namespace ubisum
