// BatchWriter: the header, the items one at a time through one Item, and the
// budget -- 256 items or 4 002 bytes, whichever comes first.
#include "core/Outbox.h"
#include "protocol/batch/BatchWriter.h"
#include "protocol/constants/ProtocolLimits.h"
#include <gtest/gtest.h>
#include <pb_decode.h>
#include <cstdint>
#include <memory>
#include <vector>

using namespace ubisum;
using namespace ubisum::batch;

namespace {

constexpr uint32_t kEpoch = 8;

// The outbox's selection: items in order, and what the writer did with each.
class FakeBatchItems : public IBatchItems {
public:
    std::vector<OutboxItem> items;
    const StatusFacts* status = nullptr;
    size_t next = 0;
    size_t takenCount = 0;
    size_t passedOverCount = 0;

    bool peek(ItemSource& source) override
    {
        if (next == items.size())
            return false;
        source = ItemSource{};
        source.item = &items[next];
        source.created = Moment{kEpoch, 1'000'000, std::nullopt};
        source.status = status;
        return true;
    }
    void taken() override
    {
        ++takenCount;
        ++next;
    }
    void passedOver() override
    {
        ++passedOverCount;
        ++next;
    }
};

// A decoded batch: the header and every item.
struct Decoded {
    ubisum_device_protocol_v1_Batch batch = ubisum_device_protocol_v1_Batch_init_zero;
    std::vector<ubisum_device_protocol_v1_Item> items;
};

bool decodeItem(pb_istream_t* stream, const pb_field_t*, void** arg)
{
    auto& items = *static_cast<std::vector<ubisum_device_protocol_v1_Item>*>(*arg);
    items.push_back(ubisum_device_protocol_v1_Item_init_zero);
    return pb_decode(stream, ubisum_device_protocol_v1_Item_fields, &items.back());
}

Decoded decode(std::span<const uint8_t> bytes)
{
    Decoded decoded;
    decoded.batch.items.funcs.decode = &decodeItem;
    decoded.batch.items.arg = &decoded.items;
    pb_istream_t stream = pb_istream_from_buffer(bytes.data(), bytes.size());
    EXPECT_TRUE(pb_decode(&stream, ubisum_device_protocol_v1_Batch_fields, &decoded.batch)) << PB_GET_ERROR(&stream);
    return decoded;
}

OutboxItem tamper(ItemSeq seq)
{
    OutboxItem item;
    item.type = MessageType::Tamper;
    item.seq = seq;
    item.incidentId = 1;
    return item;
}

class BatchWriterTest : public ::testing::Test {
protected:
    BatchWriterTest()
    {
        header.deviceId = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
        header.bootEpoch = kEpoch;
        header.batchId = 17;
        facts.identity.model = "UB-BIKE-1";
        facts.identity.fwVersion = "0.9.6";
        items.status = &facts;
    }

    std::unique_ptr<BatchWriter> writer = std::make_unique<BatchWriter>();
    BatchHeader header;
    StatusFacts facts;
    FakeBatchItems items;
    Moment now{kEpoch, 2'000'000, std::nullopt};
};

} // namespace

TEST_F(BatchWriterTest, Header)
{
    items.items.push_back(tamper(1));
    header.lastCmdSeq = 41;
    header.configHash = std::array<uint8_t, 16>{0x23};
    header.replyFaultCount = 2;
    header.lastReplyFault = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH;
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    const Decoded decoded = decode(payload->bytes);
    const auto& batch = decoded.batch;
    EXPECT_EQ(batch.v, 1u);
    ASSERT_EQ(batch.device_id.size, 16u);
    EXPECT_EQ(batch.device_id.bytes[15], 16);
    EXPECT_EQ(batch.boot_epoch, kEpoch);
    EXPECT_EQ(batch.batch_id, 17u);
    EXPECT_TRUE(batch.has_last_cmd_seq);
    EXPECT_EQ(batch.last_cmd_seq, 41u);
    EXPECT_TRUE(batch.has_config_hash);
    EXPECT_EQ(batch.config_hash.bytes[0], 0x23);
    EXPECT_EQ(batch.reply_timeout_s, 30u);
    EXPECT_EQ(batch.reply_faults.count, 2u);
    EXPECT_TRUE(batch.reply_faults.has_last_reason);
    EXPECT_EQ(batch.reply_faults.last_reason, ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH);
}

// Before the first command and the first configuration; the counter at 0:
// its count written, its reason not.
TEST_F(BatchWriterTest, TheHeaderOfAFreshDevice)
{
    items.items.push_back(tamper(1));
    header.lastReplyFault = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH;
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    const Decoded decoded = decode(payload->bytes);
    const auto& batch = decoded.batch;
    EXPECT_FALSE(batch.has_last_cmd_seq);
    EXPECT_FALSE(batch.has_config_hash);
    EXPECT_TRUE(batch.has_reply_faults);
    EXPECT_TRUE(batch.reply_faults.has_count);
    EXPECT_EQ(batch.reply_faults.count, 0u);
    EXPECT_FALSE(batch.reply_faults.has_last_reason) << "exactly when the count is at least 1";
}

TEST_F(BatchWriterTest, ItemsInOrder)
{
    for (ItemSeq seq : {5u, 3u, 9u})
        items.items.push_back(tamper(seq));
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    EXPECT_EQ(payload->itemCount, 3u);
    EXPECT_EQ(items.takenCount, 3u);
    const Decoded decoded = decode(payload->bytes);
    ASSERT_EQ(decoded.items.size(), 3u);
    EXPECT_EQ(decoded.items[0].seq, 5u);
    EXPECT_EQ(decoded.items[1].seq, 3u);
    EXPECT_EQ(decoded.items[2].seq, 9u);
    EXPECT_EQ(decoded.items[0].age_ms, 1000u);
}

TEST_F(BatchWriterTest, NoItemNoBatch)
{
    EXPECT_FALSE(writer->write(header, items, now));
}

// An item its source cannot fill is passed over; the others go.
TEST_F(BatchWriterTest, AnItemThatCannotBeWrittenIsPassedOver)
{
    items.items.push_back(tamper(1));
    OutboxItem report;
    report.type = MessageType::FaultReport;  // No content given.
    report.seq = 2;
    items.items.push_back(report);
    items.items.push_back(tamper(3));
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    EXPECT_EQ(payload->itemCount, 2u);
    EXPECT_EQ(items.passedOverCount, 1u);
    const Decoded decoded = decode(payload->bytes);
    ASSERT_EQ(decoded.items.size(), 2u);
    EXPECT_EQ(decoded.items[1].seq, 3u);
}

// Two in a row: a field the first item had is absent in the second's bytes.
TEST_F(BatchWriterTest, TwoInARow)
{
    OutboxItem first;
    first.type = MessageType::Heartbeat;
    first.seq = 1;
    first.state = State::Incident;
    first.incidentId = 9;
    OutboxItem second = first;
    second.seq = 2;
    second.state = State::Guard;
    items.items = {first, second};
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    const Decoded decoded = decode(payload->bytes);
    ASSERT_EQ(decoded.items.size(), 2u);
    EXPECT_TRUE(decoded.items[0].has_incident_id);
    EXPECT_TRUE(decoded.items[0].body.heartbeat.outbox.has_track_points_thinned);
    EXPECT_FALSE(decoded.items[1].has_incident_id);
    EXPECT_FALSE(decoded.items[1].body.heartbeat.outbox.has_track_points_thinned);
}

// Small items: the count stops the batch at 256; the rest wait.
TEST_F(BatchWriterTest, AtMost256Items)
{
    for (ItemSeq seq = 1; seq <= 300; ++seq)
        items.items.push_back(tamper(seq));
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    EXPECT_EQ(payload->itemCount, constants::kMaxItemsPerBatch);
    EXPECT_EQ(items.next, constants::kMaxItemsPerBatch);
    EXPECT_LE(payload->bytes.size(), constants::kBatchPayloadBudget);
    EXPECT_EQ(decode(payload->bytes).items.size(), constants::kMaxItemsPerBatch);
}

// Large items: the byte budget stops the batch before it is passed; the
// item that did not fit is neither taken nor passed over.
TEST_F(BatchWriterTest, TheByteBudget)
{
    std::array<uint32_t, kCounterCount> counters{};
    counters.fill(UINT32_MAX);
    facts.counters = counters;
    facts.identity.hwRev = "lilygo-t-sim7080g";
    for (ItemSeq seq = 1; seq <= 100; ++seq)
    {
        OutboxItem heartbeat;
        heartbeat.type = MessageType::Heartbeat;
        heartbeat.seq = 0x7FFFFFF0 + seq;
        items.items.push_back(heartbeat);
    }
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    EXPECT_LT(payload->itemCount, 100u);
    EXPECT_GT(payload->itemCount, 1u);
    EXPECT_EQ(items.takenCount, payload->itemCount);
    EXPECT_EQ(items.passedOverCount, 0u);
    EXPECT_LE(payload->bytes.size(), constants::kBatchPayloadBudget);
    // One more item would not have fit.
    const size_t itemBytes = payload->bytes.size() / payload->itemCount;
    EXPECT_GT(payload->bytes.size() + itemBytes, constants::kBatchPayloadBudget);
    EXPECT_EQ(decode(payload->bytes).items.size(), payload->itemCount);
}

// The payload lies where the envelope's prefix ends, inside the request buffer.
TEST_F(BatchWriterTest, ThePayloadLiesAtItsOffset)
{
    items.items.push_back(tamper(1));
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    EXPECT_EQ(payload->bytes.data(), writer->requestBuffer().data() + BatchWriter::kPayloadOffset);
}

// The one Item is cleared byte by byte between items: a list of another body
// (the union's later members) never keeps the previous item's count.
TEST_F(BatchWriterTest, NoCountLeftFromThePreviousItem)
{
    OutboxItem start;
    start.type = MessageType::IncidentStart;
    start.seq = 1;
    start.reasons = StateReasons::of(StateReason::NoKey);
    OutboxItem heartbeat;
    heartbeat.type = MessageType::Heartbeat;
    heartbeat.seq = 2;
    items.items = {start, heartbeat};
    const auto payload = writer->write(header, items, now);
    ASSERT_TRUE(payload);
    const Decoded decoded = decode(payload->bytes);
    ASSERT_EQ(decoded.items.size(), 2u);
    const auto& report = decoded.items[1].body.heartbeat;
    EXPECT_EQ(report.identity.capabilities_count, 0u);
    EXPECT_EQ(report.health_marks_count, 0u);
    EXPECT_EQ(report.tamper_loops_count, 0u);
    EXPECT_EQ(report.counters_count, 0u);
}
