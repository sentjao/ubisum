#include "protocol/batch/BatchWriter.h"
#include "protocol/batch/ItemMapper.h"
#include <pb_encode.h>
#include <cstring>

namespace ubisum::batch {

std::optional<BatchPayload> BatchWriter::write(const BatchHeader& header, IBatchItems& items, const Moment& now)
{
    ubisum_device_protocol_v1_Batch batch = ubisum_device_protocol_v1_Batch_init_zero;
    fillHeader(header, batch);

    Writing writing{this, &items, &now, 0};
    batch.items.funcs.encode = &BatchWriter::encodeItems;
    batch.items.arg = &writing;

    uint8_t* payload = buffer_.data() + kPayloadOffset;
    pb_ostream_t stream = pb_ostream_from_buffer(payload, constants::kBatchPayloadBudget);
    if (!pb_encode(&stream, ubisum_device_protocol_v1_Batch_fields, &batch))
        return std::nullopt;
    if (writing.count == 0)
        return std::nullopt;
    return BatchPayload{std::span<const uint8_t>(payload, stream.bytes_written), writing.count};
}

void BatchWriter::fillHeader(const BatchHeader& header, ubisum_device_protocol_v1_Batch& batch)
{
    batch.has_v = true;
    batch.v = constants::kProtocolVersion;
    batch.has_device_id = true;
    batch.device_id.size = static_cast<pb_size_t>(header.deviceId.size());
    std::memcpy(batch.device_id.bytes, header.deviceId.data(), header.deviceId.size());
    batch.has_boot_epoch = header.bootEpoch != 0;
    batch.boot_epoch = header.bootEpoch;
    batch.has_batch_id = header.batchId != 0;
    batch.batch_id = header.batchId;
    batch.has_last_cmd_seq = header.lastCmdSeq != 0;
    batch.last_cmd_seq = header.lastCmdSeq;
    if (header.configHash)
    {
        batch.has_config_hash = true;
        batch.config_hash.size = static_cast<pb_size_t>(header.configHash->size());
        std::memcpy(batch.config_hash.bytes, header.configHash->data(), header.configHash->size());
    }
    batch.has_reply_timeout_s = true;
    batch.reply_timeout_s = constants::kReplyTimeoutS;

    batch.has_reply_faults = true;
    batch.reply_faults.has_count = true;
    batch.reply_faults.count = header.replyFaultCount;
    batch.reply_faults.has_last_reason = header.replyFaultCount >= 1 && header.lastReplyFault.has_value();
    if (batch.reply_faults.has_last_reason)
        batch.reply_faults.last_reason = *header.lastReplyFault;
}

bool BatchWriter::encodeItems(pb_ostream_t* stream, const pb_field_t* field, void* const* arg)
{
    auto& writing = *static_cast<Writing*>(*arg);
    while (writing.count < constants::kMaxItemsPerBatch)
    {
        if (!writing.writer->encodeItem(stream, field, writing))
            return false;
        if (writing.items == nullptr)
            break;
    }
    return true;
}

// Writes the next item if it fits. Clears writing.items when the batch is
// complete: no item left, or the next does not fit the budget.
bool BatchWriter::encodeItem(pb_ostream_t* stream, const pb_field_t* field, Writing& writing)
{
    ItemSource source;
    if (!writing.items->peek(source))
    {
        writing.items = nullptr;
        return true;
    }
    ubisum_device_protocol_v1_Item& item = freshItem();
    if (!ItemMapper::fill(source, *writing.now, item))
    {
        writing.items->passedOver();
        return true;
    }

    size_t itemSize = 0;
    if (!pb_get_encoded_size(&itemSize, ubisum_device_protocol_v1_Item_fields, &item))
        return false;
    pb_ostream_t frame = PB_OSTREAM_SIZING;
    if (!pb_encode_tag_for_field(&frame, field) || !pb_encode_varint(&frame, itemSize))
        return false;
    if (stream->bytes_written + frame.bytes_written + itemSize > constants::kBatchPayloadBudget)
    {
        writing.items = nullptr;
        return true;
    }

    if (!pb_encode_tag_for_field(stream, field) ||
        !pb_encode_submessage(stream, ubisum_device_protocol_v1_Item_fields, &item))
        return false;
    writing.items->taken();
    ++writing.count;
    return true;
}

// Cleared byte by byte: nanopb's init_zero sets only the first member of the
// body union, and every other body's bytes would keep the previous item's
// values -- a list count among them.
ubisum_device_protocol_v1_Item& BatchWriter::freshItem()
{
    std::memset(&item_, 0, sizeof(item_));
    return item_;
}

} // namespace ubisum::batch
