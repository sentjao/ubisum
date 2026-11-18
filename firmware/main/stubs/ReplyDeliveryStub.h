// Temporary: removed when the protocol lands.
#pragma once
#include "core/loop/IReplyDelivery.h"

namespace ubisum {

// No transport and no reply reader yet: there is never a reply to apply.
class ReplyDeliveryStub : public IReplyDelivery {
public:
    void step(uint64_t, ICommandIntake&) override {}
};

} // namespace ubisum
