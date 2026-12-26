// The contract's invalid replies, shared with the backend: every sample below
// invalid/reply/ is read against the committed batch, and the reader's
// verdict must be the one a person wrote in its .verdict.json. What the reader
// decides is checked here: the class, the backup path, the counter's reason;
// whether the items are deleted and the clock set follow from a sound reply's
// kind and time. No sample carries commands yet, so L never moves.
#include "SampleFiles.h"
#include "TestKeys.h"
#include "protocol/reply/ReplyReader.h"
#include <psa/crypto.h>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::reply;
using namespace ubisum::tests;

namespace {

using Reason = ubisum_device_protocol_v1_ReplyFaultReason;

constexpr const char* kFolder  = "invalid/reply";
constexpr const char* kVerdict = ".verdict.json";
constexpr uint32_t    kBatchId = 17;

// The sample names below invalid/reply/, sorted: one test per sample.
std::vector<std::string> sampleNames()
{
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(samplePath(kFolder)))
    {
        const std::string file = entry.path().filename().string();
        if (file.ends_with(kVerdict))
        {
            names.push_back(file.substr(0, file.size() - std::string(kVerdict).size()));
        }
    }
    std::ranges::sort(names);
    return names;
}

std::optional<Reason> reasonOf(const nlohmann::json& value)
{
    static const std::map<std::string, Reason> kReasons = {
        {"DEVICE_ID_MISMATCH",    ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DEVICE_ID_MISMATCH},
        {"BATCH_MISMATCH",        ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BATCH_MISMATCH},
        {"DIGEST_MISMATCH",       ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH},
        {"BROKEN_FRAME",          ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BROKEN_FRAME},
        {"TOO_MANY_COMMANDS",     ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_TOO_MANY_COMMANDS},
        {"INVALID_HEADER",        ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_INVALID_HEADER},
        {"VERSION_MISMATCH",      ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_VERSION_MISMATCH},
        {"SERVER_TIME_INVALID",   ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_SERVER_TIME_INVALID},
        {"CMD_SEQ_NOT_ASCENDING", ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_NOT_ASCENDING},
        {"FAULT_ACK_INVALID",     ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_FAULT_ACK_INVALID},
        {"CMD_SEQ_MISSING",       ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_MISSING},
    };
    if (value.is_null())
    {
        return std::nullopt;
    }
    const auto found = kReasons.find(value.get<std::string>());
    EXPECT_NE(found, kReasons.end()) << "unknown counter reason " << value;
    return found == kReasons.end() ? std::nullopt : std::optional<Reason>(found->second);
}

// The partial fault a sound reply counts; a sample shows one at most.
std::optional<Reason> partialFault(const SoundReply& reply)
{
    EXPECT_FALSE(reply.serverTimeInvalid() && reply.faultAckInvalid()) << "two partial faults in one sample";
    if (reply.serverTimeInvalid())
    {
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_SERVER_TIME_INVALID;
    }
    if (reply.faultAckInvalid())
    {
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_FAULT_ACK_INVALID;
    }
    return std::nullopt;
}

class InvalidReplyTest : public ::testing::TestWithParam<std::string> {
protected:
    void SetUp() override
    {
        ASSERT_EQ(keys_.add(kidFromText(readSampleText("keys/test-cloud.kid")), publicPointFromDer("keys/test-cloud.public.der")), PSA_SUCCESS);
        const Bytes deviceKid = kidFromText(readSampleText("keys/test-device.kid"));
        const Bytes digest    = jsonHex(readSampleText("vectors/batch-envelope.json"), "batch_digest");
        std::copy(deviceKid.begin(), deviceKid.end(), sent_.deviceId.begin());
        std::copy(digest.begin(), digest.end(), sent_.digest.bytes.begin());
        sent_.batchId = kBatchId;
    }

    PsaCrypto         psa_;
    TestCloudKeyStore keys_;
    SentBatch         sent_;
    ReplyReader       reader_{keys_};
};

} // namespace

TEST_P(InvalidReplyTest, TheReaderGivesTheSamplesVerdict) {
    const std::string name    = std::string(kFolder) + "/" + GetParam();
    const auto        verdict = nlohmann::json::parse(readSampleText(name + kVerdict));
    const auto&       device  = verdict.at("device");
    ASSERT_TRUE(device.at("commands").empty()) << "a sample with commands needs this test to check them";

    const Bytes message = readSampleBytes(name + ".bin");
    const auto  reply   = reader_.read(message, sent_);

    const int expectedClass = device.at("cls").get<int>();
    if (expectedClass == 0)
    {
        ASSERT_TRUE(reply) << "refused with class " << static_cast<int>(reply.error().replyClass);
        EXPECT_EQ(partialFault(*reply), reasonOf(device.at("counter_reason")));
        EXPECT_EQ(reply->kind == ReplyKind::Acknowledgement, device.at("items_deleted").get<bool>());
        EXPECT_EQ(!reply->serverTimeInvalid(), device.at("clock_set").get<bool>());
        EXPECT_FALSE(device.at("counts_toward_backup").get<bool>());
    }
    else
    {
        ASSERT_FALSE(reply) << "read as sound";
        EXPECT_EQ(static_cast<int>(reply.error().replyClass), expectedClass);
        EXPECT_EQ(reply.error().reason, reasonOf(device.at("counter_reason")));
        EXPECT_EQ(reply.error().countsTowardBackupPath(), device.at("counts_toward_backup").get<bool>());
        EXPECT_FALSE(device.at("items_deleted").get<bool>());
        EXPECT_FALSE(device.at("clock_set").get<bool>());
    }
    EXPECT_FALSE(device.at("l_moves").get<bool>());
}

INSTANTIATE_TEST_SUITE_P(Contract, InvalidReplyTest, ::testing::ValuesIn(sampleNames()),
                         [](const ::testing::TestParamInfo<std::string>& info) {
                             std::string name = info.param;
                             std::ranges::replace(name, '-', '_');
                             return name;
                         });
