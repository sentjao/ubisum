// The commands of a sound reply: their numbers (table C's two faults), each
// body decoded from its place and judged (table D), and what core gets.
#include "ProtoBytes.h"
#include "protocol/commands/ImagePath.h"
#include "protocol/commands/ReplyCommands.h"
#include "protocol/reply/ReplyFrameReader.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::commands;
using namespace ubisum::tests;

namespace {

constexpr uint32_t kCommands      = 9;
constexpr uint32_t kSeq           = 1;
constexpr uint32_t kStolen        = 10;
constexpr uint32_t kCloseIncident = 11;
constexpr uint32_t kCloseStolen   = 12;
constexpr uint32_t kSetConfig     = 13;
constexpr uint32_t kOta           = 14;

constexpr auto kMissing     = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_MISSING;
constexpr auto kNotAscending = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_NOT_ASCENDING;

Bytes withSeq(uint32_t seq, const Bytes& body)
{
    return concat({uintField(kSeq, seq), body});
}

Bytes hash(size_t size = 16)
{
    Bytes bytes(size);
    for (size_t i = 0; i < size; ++i)
    {
        bytes[i] = static_cast<uint8_t>(0xa0 + i);
    }
    return bytes;
}

Bytes setConfig(const Bytes& config, const Bytes& configHash)
{
    return lenField(kSetConfig, concat({lenField(1, config), lenField(2, configHash)}));
}

Bytes ota(uint64_t limitS, const std::string& path)
{
    return lenField(kOta, concat({uintField(1, limitS), lenField(2, Bytes(path.begin(), path.end()))}));
}

class ReplyCommandsTest : public ::testing::Test {
protected:
    // The commands through the real frame: the places are stage 1's.
    std::optional<ubisum_device_protocol_v1_ReplyFaultReason> load(const std::vector<Bytes>& commands)
    {
        payload_.clear();
        for (const Bytes& command : commands)
        {
            payload_ = concat({payload_, lenField(kCommands, command)});
        }
        EXPECT_FALSE(frame_.read(payload_));
        return replyCommands_.load(frame_.commands(), payload_);
    }

    // One command numbered 1, decoded.
    DecodedCommand decodeOne(const Bytes& body)
    {
        EXPECT_FALSE(load({withSeq(1, body)}));
        EXPECT_EQ(replyCommands_.count(), 1u);
        return replyCommands_.decode(0);
    }

    void expectRefused(const Bytes& body, NackReason reason, InvalidReason invalid, uint32_t field)
    {
        const DecodedCommand command = decodeOne(body);
        ASSERT_EQ(command.kind(), CommandKind::Refused);
        EXPECT_EQ(command.refusal().reason, reason);
        if (reason != NackReason::InvalidCommand)
            return;
        EXPECT_EQ(command.refusal().invalid, invalid);
        EXPECT_EQ(command.refusal().field, field);
    }

    Bytes                   payload_;
    reply::ReplyFrameReader frame_;
    ReplyCommands           replyCommands_;
};

} // namespace

// Gaps are normal; the numbers go to the processor as they are.
TEST_F(ReplyCommandsTest, NumbersStrictlyAscending) {
    EXPECT_FALSE(load({withSeq(43, lenField(kStolen, {})), withSeq(45, lenField(kStolen, {}))}));
    ASSERT_EQ(replyCommands_.count(), 2u);
    EXPECT_EQ(replyCommands_.seq(0), 43u);
    EXPECT_EQ(replyCommands_.seq(1), 45u);
    EXPECT_FALSE(load({}));
    EXPECT_EQ(replyCommands_.count(), 0u);
}

// ★13 and the order: no command of the reply is offered.
TEST_F(ReplyCommandsTest, BadNumbersOfferNoCommand) {
    const Bytes body = lenField(kStolen, {});
    EXPECT_EQ(load({withSeq(43, body), body}), kMissing);
    EXPECT_EQ(replyCommands_.count(), 0u);
    EXPECT_EQ(load({withSeq(0, body)}), kMissing);
    EXPECT_EQ(load({{}}), kMissing);
    EXPECT_EQ(load({withSeq(44, body), withSeq(43, body)}), kNotAscending);
    EXPECT_EQ(replyCommands_.count(), 0u);
    EXPECT_EQ(load({withSeq(43, body), withSeq(43, body)}), kNotAscending);
    // Both faults: the missing number is the one reported.
    EXPECT_EQ(load({withSeq(44, body), withSeq(43, body), withSeq(0, body)}), kMissing);
}

TEST_F(ReplyCommandsTest, EachCommandToCore) {
    EXPECT_EQ(decodeOne(lenField(kStolen, {})).kind(), CommandKind::Stolen);

    DecodedCommand command = decodeOne(lenField(kCloseIncident, uintField(1, 7)));
    ASSERT_EQ(command.kind(), CommandKind::CloseIncident);
    EXPECT_EQ(command.incident(), 7u);

    command = decodeOne(lenField(kCloseStolen, uintField(1, 8)));
    ASSERT_EQ(command.kind(), CommandKind::CloseStolen);
    EXPECT_EQ(command.incident(), 8u);

    command = decodeOne(setConfig({0x0a, 0x01, 0x02}, hash()));
    ASSERT_EQ(command.kind(), CommandKind::SetConfig);
    EXPECT_EQ(Bytes(command.config().begin(), command.config().end()), (Bytes{0x0a, 0x01, 0x02}));
    EXPECT_EQ(Bytes(command.configHash().begin(), command.configHash().end()), hash());

    command = decodeOne(ota(30, "/ota/1.4.2/ubisum-fw.bin"));
    ASSERT_EQ(command.kind(), CommandKind::Ota);
    EXPECT_EQ(command.limitUs(), 30'000'000u);
    EXPECT_EQ(command.imagePath(), "/ota/1.4.2/ubisum-fw.bin");
}

// ★17: a limit of 0 is the machine's to refuse, not the validator's.
TEST_F(ReplyCommandsTest, AZeroLimitGoesToTheMachine) {
    const DecodedCommand command = decodeOne(ota(0, "/ota/fw.bin"));
    ASSERT_EQ(command.kind(), CommandKind::Ota);
    EXPECT_EQ(command.limitUs(), 0u);
}

// Table D: no body, or a body this firmware does not know.
TEST_F(ReplyCommandsTest, UnknownCommand) {
    expectRefused({}, NackReason::UnknownCommand, InvalidReason::Undecodable, 0);
    expectRefused(lenField(20, {0x08, 0x01}), NackReason::UnknownCommand, InvalidReason::Undecodable, 0);
}

// F-4: the same branch twice is merged; of two different ones the last counts.
TEST_F(ReplyCommandsTest, BranchesAsProtobufReadsThem) {
    DecodedCommand command = decodeOne(concat({lenField(kCloseIncident, {}), lenField(kCloseIncident, uintField(1, 7))}));
    ASSERT_EQ(command.kind(), CommandKind::CloseIncident);
    EXPECT_EQ(command.incident(), 7u);

    command = decodeOne(concat({lenField(kSetConfig, lenField(1, {0x01})), lenField(kSetConfig, lenField(2, hash()))}));
    EXPECT_EQ(command.kind(), CommandKind::SetConfig);

    command = decodeOne(concat({lenField(kStolen, {}), lenField(kCloseIncident, uintField(1, 7))}));
    ASSERT_EQ(command.kind(), CommandKind::CloseIncident);
    EXPECT_EQ(command.incident(), 7u);

    EXPECT_EQ(decodeOne(concat({lenField(kCloseIncident, uintField(1, 7)), lenField(kStolen, {})})).kind(), CommandKind::Stolen);
}

// ★19 and HLD99-1: the body does not decode -- Undecodable, without a field.
TEST_F(ReplyCommandsTest, Undecodable) {
    const std::vector<std::pair<std::string, Bytes>> bodies = {
        {"a config longer than its buffer", setConfig(Bytes(1025, 0x01), hash())},
        {"a config_hash of 17 bytes", setConfig({0x01}, hash(17))},
        {"an image path of 129 bytes", ota(30, "/" + std::string(128, 'a'))},
        {"incident_id of the wrong wire type", lenField(kCloseIncident, lenField(1, {0x07}))},
        {"incident_id above 32 bits", lenField(kCloseIncident, uintField(1, 1ull << 32))},
        {"incident_id negative", lenField(kCloseIncident, intField(1, -1))},
        {"a body cut inside", lenField(kCloseIncident, {0x08})},
        {"a body of the wrong wire type", uintField(kCloseIncident, 7)},
    };
    for (const auto& [name, body] : bodies)
    {
        SCOPED_TRACE(name);
        expectRefused(body, NackReason::InvalidCommand, InvalidReason::Undecodable, 0);
    }
}

// A needed field missing: its number in the body.
TEST_F(ReplyCommandsTest, FieldMissing) {
    expectRefused(lenField(kCloseIncident, {}), NackReason::InvalidCommand, InvalidReason::FieldMissing, 1);
    expectRefused(lenField(kCloseStolen, {}), NackReason::InvalidCommand, InvalidReason::FieldMissing, 1);
    expectRefused(lenField(kSetConfig, lenField(2, hash())), NackReason::InvalidCommand, InvalidReason::FieldMissing, 1);
    expectRefused(lenField(kSetConfig, lenField(1, {0x01})), NackReason::InvalidCommand, InvalidReason::FieldMissing, 2);
    expectRefused(lenField(kOta, lenField(2, {'/', 'a'})), NackReason::InvalidCommand, InvalidReason::FieldMissing, 1);
    expectRefused(lenField(kOta, uintField(1, 30)), NackReason::InvalidCommand, InvalidReason::FieldMissing, 2);
}

// A needed field out of range.
TEST_F(ReplyCommandsTest, FieldOutOfRange) {
    expectRefused(lenField(kCloseIncident, uintField(1, 0)), NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 1);
    expectRefused(lenField(kCloseStolen, uintField(1, 0)), NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 1);
    expectRefused(setConfig({0x01}, hash(15)), NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 2);
    expectRefused(ota(30, "//other.example/ota/fw.bin"), NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 2);
    expectRefused(ota(30, ""), NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 2);
}

// An unknown extra field in a body is ignored.
TEST_F(ReplyCommandsTest, AnUnknownFieldInABodyIsIgnored) {
    const DecodedCommand command = decodeOne(lenField(kCloseIncident, concat({uintField(1, 7), lenField(9, {0x01, 0x02})})));
    ASSERT_EQ(command.kind(), CommandKind::CloseIncident);
    EXPECT_EQ(command.incident(), 7u);
}

// F-7, a known gap: a NUL ends the path; the visible part is what is taken.
TEST_F(ReplyCommandsTest, ANulEndsTheImagePath) {
    const DecodedCommand command = decodeOne(ota(30, std::string("/ota/fw.bin\0junk", 16)));
    ASSERT_EQ(command.kind(), CommandKind::Ota);
    EXPECT_EQ(command.imagePath(), "/ota/fw.bin");
}

// A body that does not decode is that command's own refusal: the next one
// decodes as usual.
TEST_F(ReplyCommandsTest, OneBadBodyDoesNotStopTheNext) {
    ASSERT_FALSE(load({withSeq(43, setConfig(Bytes(1025, 0x01), hash())), withSeq(44, lenField(kStolen, {}))}));
    ASSERT_EQ(replyCommands_.count(), 2u);
    EXPECT_EQ(replyCommands_.decode(0).kind(), CommandKind::Refused);
    EXPECT_EQ(replyCommands_.decode(1).kind(), CommandKind::Stolen);
}

TEST(ImagePath, TheAllowList) {
    for (const char* path : {"/ota/1.4.2/ubisum-fw.bin", "/a", "/A_b-c.d", "/x/y/z", "/a..b", "/-x"})
    {
        EXPECT_TRUE(ImagePath::isValid(path)) << path;
    }
    for (const char* path : {"", "/", "a/b", "//host/x", "/a/", "/a//b", "/.", "/..", "/a/../b", "/.hidden", "/a\\b", "/a?b", "/a#b",
                             "/a%2e", "/a b", "/a\n", "https://host/a"})
    {
        EXPECT_FALSE(ImagePath::isValid(path)) << path;
    }
}
