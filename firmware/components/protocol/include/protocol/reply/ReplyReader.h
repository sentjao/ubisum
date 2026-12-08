#pragma once
#include "protocol/envelope/EnvelopeReader.h"
#include "protocol/envelope/ICloudKeyStore.h"
#include "protocol/reply/ReplyFrameReader.h"
#include "protocol/reply/ReplyVerdict.h"
#include "protocol/reply/SentBatch.h"
#include <cstdint>
#include <expected>
#include <span>

namespace ubisum::reply {

// Reads a reply in its order; the first step that fails gives the verdict
// and nothing after it is read: the envelope (class 1), the version (class 3,
// a probe that does not decode is a broken frame), the frame (class 3), the
// header's shape (class 3), then, only after the whole walk, the binding
// against the batch sent (class 2). A reply that passes is sound: the parts
// it carries are checked for the partial faults it can show here (the
// server's time, fault_ack); the commands' numbers are checked when they are
// taken.
//
// One object, built once: it owns the places table and the merged fault_ack.
class ReplyReader {
public:
    explicit ReplyReader(const envelope::ICloudKeyStore& keys);

    std::expected<SoundReply, RefusedReply> read(std::span<const uint8_t> message, const SentBatch& sent);

private:
    envelope::EnvelopeReader envelope_;
    ReplyFrameReader         frame_;
};

} // namespace ubisum::reply
