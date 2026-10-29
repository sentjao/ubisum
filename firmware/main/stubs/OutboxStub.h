// Temporary: removed when the sending side lands (spec "Commands and protocol").
#pragma once
#include "core/ILog.h"
#include "core/IOutbox.h"
#include "core/Outbox.h"
#include "core/Types.h"

namespace ubisum {

// What would be sent, in the log.
class OutboxStub : public IOutbox {
public:
    explicit OutboxStub(ILog& log) : log_(log) {}

    void enqueue(const OutboxItem& item) override
    {
        log_.info(kTag, "would send %s in %s/%s", messageName(item.type), stateName(item.state),
                  movementName(item.movement));
    }
    void requestSession() override { log_.info(kTag, "would open a session"); }

private:
    static constexpr const char* kTag = "outbox";
    ILog& log_;
};

} // namespace ubisum
