#pragma once
#include "core/Types.h"
#include "protocol/reply/SentBatch.h"
#include <cstdint>
#include <span>

namespace ubisum::session {

// A batch ready to go: the signed message, what its reply must answer, and the
// numbers of its items. Views into the desk's buffers, valid until the next
// request.
struct BuiltBatch {
    std::span<const uint8_t> message;
    reply::SentBatch         sent;
    std::span<const ItemSeq> seqs;
};

} // namespace ubisum::session
