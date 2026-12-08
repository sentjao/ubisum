#pragma once
#include "protocol/envelope/BatchDigest.h"
#include "protocol/envelope/Kid.h"
#include <cstdint>

namespace ubisum::reply {

// The batch a reply must answer: the binding is checked against it.
struct SentBatch {
    envelope::Kid         deviceId = {};
    uint32_t              batchId  = 0;
    envelope::BatchDigest digest;
};

} // namespace ubisum::reply
