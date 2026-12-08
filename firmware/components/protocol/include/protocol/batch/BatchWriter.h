#pragma once
#include "protocol.pb.h"
#include "protocol/batch/BatchHeader.h"
#include "protocol/batch/IBatchItems.h"
#include "protocol/batch/Moment.h"
#include "protocol/constants/ProtocolLimits.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::batch {

// A batch's payload as written: where it lies in the request buffer, and how
// many items it holds.
struct BatchPayload {
    std::span<const uint8_t> bytes;
    size_t                   itemCount = 0;
};

// Writes the Batch payload: the header, then the items one at a time through
// one Item struct (freshItem()), each encoded and forgotten before the next,
// until the items run out, 256 are written, or the next one would pass the
// payload budget. Owns the request buffer: the payload is written at the
// offset the envelope's longest prefix needs, so the envelope is built around
// it without a copy.
//
// One object, built once and never on a stack: the buffer and the Item are
// several kilobytes.
class BatchWriter {
public:
    // The envelope's longest prefix before the payload.
    static constexpr size_t kPayloadOffset = 28;
    static_assert(kPayloadOffset + constants::kBatchPayloadBudget <= constants::kRequestLimit);

    // Answers nothing when no item was written: a batch holds at least one.
    // The payload stays valid until the next write.
    std::optional<BatchPayload> write(const BatchHeader& header, IBatchItems& items, const Moment& now);

    // The request buffer, for the envelope around the payload.
    std::span<uint8_t> requestBuffer() { return buffer_; }

private:
    // The state of one write, for the items' callback.
    struct Writing {
        BatchWriter*  writer = nullptr;
        IBatchItems*  items  = nullptr;
        const Moment* now    = nullptr;
        size_t        count  = 0;
    };

    static void fillHeader(const BatchHeader& header, ubisum_device_protocol_v1_Batch& batch);
    static bool encodeItems(pb_ostream_t* stream, const pb_field_t* field, void* const* arg);
    bool encodeItem(pb_ostream_t* stream, const pb_field_t* field, Writing& writing);
    // The one Item, all zero: a field set for the previous item is never left in the next.
    ubisum_device_protocol_v1_Item& freshItem();

    std::array<uint8_t, constants::kRequestLimit> buffer_ = {};
    ubisum_device_protocol_v1_Item                item_   = ubisum_device_protocol_v1_Item_init_zero;
};

} // namespace ubisum::batch
