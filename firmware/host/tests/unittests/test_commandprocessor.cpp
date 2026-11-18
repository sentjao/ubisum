// The command processor: the loop's command port. One command per take, the
// next only after delivered(); repeats skipped by order; the gates read the
// state at the moment of the take, stop the reply and clear the rest; the
// reply is checked and let go only in take(), at every end.
#include "commands/FakeCommandSeqView.h"
#include "commands/FakeConfigIntake.h"
#include "commands/FakeOtaIntake.h"
#include "commands/FakePowerModeView.h"
#include "commands/FakeReplyCommands.h"
#include "commands/ReplyCommand.h"
#include "commands/TestCommandData.h"
#include "core/commands/CommandProcessor.h"
#include "loop/FakeFaultSink.h"
#include "services/FakeDiagnostics.h"
#include <gtest/gtest.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

struct Fix {
    FakeCommandSeqView commandSeq;
    FakePowerModeView  power;
    FakeConfigIntake   config;
    FakeOtaIntake      ota;
    FakeDiagnostics    diagnostics;
    FakeFaultSink      faults;
    CommandProcessor   processor{CommandProcessorDeps{commandSeq, power, config, ota, diagnostics, faults}};

    // The loop's part: take, handle (the machine moves L), delivered.
    std::optional<Event> pass()
    {
        const std::optional<Event> e = processor.take();
        if (e)
        {
            commandSeq.last = e->cmdSeq();
            processor.delivered(*e);
        }
        return e;
    }
};

std::vector<ReplyCommand> stolenAt(std::initializer_list<CmdSeq> seqs)
{
    std::vector<ReplyCommand> c;
    for (const CmdSeq s : seqs)
    {
        c.push_back(ReplyCommand{s, DecodedCommand::stolen()});
    }
    return c;
}

constexpr CommandRefusal kUnknown{NackReason::UnknownCommand, InvalidReason::Undecodable, 0};

// A reply that decodes every body into the same scratch storage, as the reply
// reader does: a body is valid only until the next decode. Even indexes are
// SET_CONFIG, odd ones OTA; each decode overwrites the bytes and the path with
// its own index.
class ScratchReplyCommands : public IReplyCommands {
public:
    explicit ScratchReplyCommands(uint8_t n) : n_(n) {}

    uint8_t count() const override { return n_; }
    CmdSeq seq(uint8_t index) const override { return 31u + index; }
    DecodedCommand decode(uint8_t index) override
    {
        bytes_.fill(index);
        path_ = "/images/" + std::to_string(index) + ".bin";
        if (index % 2 == 0)
            return DecodedCommand::setConfig(bytes_, hashOf(index));
        return DecodedCommand::ota(1'000'000u * (index + 1), path_);
    }

    static ConfigHash hashOf(uint8_t index)
    {
        ConfigHash h{};
        h.fill(static_cast<uint8_t>(0xA0 + index));
        return h;
    }

private:
    uint8_t                n_;
    std::array<uint8_t, 6> bytes_{};
    std::string            path_;
};

}  // namespace

// begin() only keeps the reply: nothing is read until the loop takes.
TEST(CommandProcessor, BeginOnlyKeepsTheReply)
{
    Fix f;
    FakeReplyCommands reply{stolenAt({5, 6})};
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_FALSE(f.processor.nonEmpty());
    f.processor.begin(reply);
    EXPECT_FALSE(f.processor.isIdle());
    EXPECT_TRUE(f.processor.nonEmpty()) << "the loop must come for the commands";
    EXPECT_TRUE(reply.decoded.empty()) << "a body decoded before its turn";
    EXPECT_EQ(reply.reads, 0) << "begin() read the reply";
}

// One command per take, in order; the next only after delivered().
TEST(CommandProcessor, OneCommandPerTakeInOrder)
{
    Fix f;
    FakeReplyCommands reply{stolenAt({5, 6, 9})};
    f.processor.begin(reply);

    std::optional<Event> e = f.processor.take();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 5u);
    f.commandSeq.last = 5;
    f.processor.delivered(*e);

    e = f.pass();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 6u);
    e = f.pass();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 9u) << "a gap in the numbers is normal";
    EXPECT_FALSE(f.pass().has_value());
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_EQ(reply.decoded, (std::vector<uint8_t>{0, 1, 2})) << "each body decoded once, in its turn";
}

// A number below L and a number equal to L are both repeats: skipped without
// an event and without decoding. Compared in order, not for equality.
TEST(CommandProcessor, NumbersBelowAndEqualToLAreSkipped)
{
    Fix f;
    f.commandSeq.last = 10;
    FakeReplyCommands reply{stolenAt({8, 10, 11})};
    f.processor.begin(reply);
    const std::optional<Event> e = f.pass();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 11u);
    EXPECT_EQ(reply.decoded, (std::vector<uint8_t>{2}));
    EXPECT_FALSE(f.pass().has_value());
    EXPECT_TRUE(f.processor.isIdle());
}

// The four ends of a reply -- empty, only repeats, a closed gate, the last
// command handed out -- each let the reply go in take(), with no event.
TEST(CommandProcessor, EveryEndLetsTheReplyGoInTake)
{
    {
        SCOPED_TRACE("empty");
        Fix f;
        FakeReplyCommands reply;
        f.processor.begin(reply);
        EXPECT_FALSE(f.processor.isIdle()) << "let go before the take";
        EXPECT_FALSE(f.processor.take().has_value());
        EXPECT_TRUE(f.processor.isIdle());
    }
    {
        SCOPED_TRACE("only repeats");
        Fix f;
        f.commandSeq.last = 4;
        FakeReplyCommands reply{stolenAt({3, 4})};
        f.processor.begin(reply);
        EXPECT_FALSE(f.processor.take().has_value());
        EXPECT_TRUE(f.processor.isIdle());
        EXPECT_TRUE(reply.decoded.empty());
    }
    {
        SCOPED_TRACE("a closed gate");
        Fix f;
        f.ota.draining = true;
        FakeReplyCommands reply{stolenAt({1})};
        f.processor.begin(reply);
        EXPECT_FALSE(f.processor.take().has_value());
        EXPECT_TRUE(f.processor.isIdle());
    }
    {
        SCOPED_TRACE("the last command handed out");
        Fix f;
        FakeReplyCommands reply{stolenAt({1})};
        f.processor.begin(reply);
        const std::optional<Event> e = f.processor.take();
        ASSERT_TRUE(e.has_value());
        EXPECT_FALSE(f.processor.isIdle()) << "let go while the machine handles the command";
        f.commandSeq.last = 1;
        f.processor.delivered(*e);
        EXPECT_FALSE(f.processor.isIdle()) << "let go in delivered()";
        EXPECT_TRUE(f.processor.nonEmpty()) << "the loop must come back to let it go";
        EXPECT_FALSE(f.processor.take().has_value());
        EXPECT_TRUE(f.processor.isIdle());
        EXPECT_FALSE(f.processor.nonEmpty());
    }
}

// Depleted: the reply stops before its first command above L; the rest is
// cleared and counted, L does not move, nothing is decoded.
TEST(CommandProcessor, DepletedStopsTheReplyAndCountsTheRest)
{
    Fix f;
    f.commandSeq.last = 4;
    f.power.mode = PowerMode::Depleted;
    FakeReplyCommands reply{stolenAt({3, 5, 6})};
    f.processor.begin(reply);
    EXPECT_FALSE(f.processor.take().has_value());
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_EQ(f.diagnostics[Counter::CommandsInDepleted], 2u) << "the repeat is not counted";
    EXPECT_TRUE(reply.decoded.empty());
    EXPECT_TRUE(f.faults.records.empty());
}

// The gate is asked at every take, after the previous command was handled:
// command 1 (or any event between) took the machine into Depleted, so the rest
// of the reply is not handed out.
TEST(CommandProcessor, GateClosedAfterAnEarlierCommandStopsTheRest)
{
    Fix f;
    FakeReplyCommands reply{stolenAt({5, 6, 7})};
    f.processor.begin(reply);
    ASSERT_TRUE(f.pass().has_value());
    f.power.mode = PowerMode::Depleted;   // e.g. BatteryReserve between two commands
    EXPECT_FALSE(f.pass().has_value());
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_EQ(f.commandSeq.last, 5u) << "L moved only for the command handed out";
    EXPECT_EQ(f.diagnostics[Counter::CommandsInDepleted], 2u);
    EXPECT_EQ(reply.decoded, (std::vector<uint8_t>{0}));
}

// The drain before the reboot into a new image stops the reply too, without
// counting: nothing about it is Depleted.
TEST(CommandProcessor, DrainBeforeRebootStopsTheReplyWithoutCounting)
{
    Fix f;
    FakeReplyCommands reply{stolenAt({5, 6})};
    f.processor.begin(reply);
    ASSERT_TRUE(f.pass().has_value());
    f.ota.draining = true;
    EXPECT_FALSE(f.pass().has_value());
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_EQ(f.diagnostics[Counter::CommandsInDepleted], 0u);
    EXPECT_EQ(reply.decoded, (std::vector<uint8_t>{0}));
}

// Each command kind becomes its event, with its number and data.
TEST(CommandProcessor, EachCommandBecomesItsEvent)
{
    const CommandRefusal invalid{NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 3};
    struct Case {
        const char*    name;
        DecodedCommand command;
        Event          expected;
    };
    const Case cases[] = {
        {"stolen", DecodedCommand::stolen(), Event::createCommand(EventType::CmdStolen, 21)},
        {"close incident", DecodedCommand::closeIncident(8), Event::createCloseIncident(21, 8)},
        {"close stolen", DecodedCommand::closeStolen(8), Event::createCloseStolen(21, 8)},
        {"set config", DecodedCommand::setConfig(kTestConfigBytes, kTestConfigHash),
         Event::createCommand(EventType::CmdSetConfig, 21)},
        {"ota", DecodedCommand::ota(300'000'000, kTestImagePath), Event::createCommand(EventType::CmdOta, 21)},
        {"unknown", DecodedCommand::refused(kUnknown), Event::createRefused(21, kUnknown)},
        {"invalid", DecodedCommand::refused(invalid), Event::createRefused(21, invalid)},
    };
    for (const Case& c : cases)
    {
        SCOPED_TRACE(c.name);
        Fix f;
        FakeReplyCommands reply{{ReplyCommand{21, c.command}}};
        f.processor.begin(reply);
        const std::optional<Event> e = f.processor.take();
        ASSERT_TRUE(e.has_value());
        EXPECT_TRUE(*e == c.expected) << eventName(e->type());
        EXPECT_TRUE(f.processor.owns(e->type()));
    }
}

// SET_CONFIG and OTA hand their data over under the command's number before
// the event leaves the processor; the bytes and the path are copied.
TEST(CommandProcessor, SetConfigAndOtaHandTheirDataOverFirst)
{
    Fix f;
    FakeReplyCommands reply{{ReplyCommand{31, DecodedCommand::setConfig(kTestConfigBytes, kTestConfigHash)},
                             ReplyCommand{32, DecodedCommand::ota(300'000'000, kTestImagePath)}}};
    f.processor.begin(reply);

    const std::optional<Event> config = f.processor.take();
    ASSERT_TRUE(config.has_value());
    ASSERT_EQ(f.config.accepted.size(), 1u) << "not handed over before the event";
    EXPECT_EQ(f.config.accepted[0].seq, 31u);
    EXPECT_EQ(f.config.accepted[0].config,
              std::vector<uint8_t>(kTestConfigBytes.begin(), kTestConfigBytes.end()));
    EXPECT_EQ(f.config.accepted[0].hash, kTestConfigHash);
    EXPECT_TRUE(f.ota.accepted.empty());
    f.commandSeq.last = 31;
    f.processor.delivered(*config);

    const std::optional<Event> ota = f.processor.take();
    ASSERT_TRUE(ota.has_value());
    ASSERT_EQ(f.ota.accepted.size(), 1u);
    EXPECT_EQ(f.ota.accepted[0].seq, 32u);
    EXPECT_EQ(f.ota.accepted[0].limitUs, 300'000'000u);
    EXPECT_EQ(f.ota.accepted[0].imagePath, kTestImagePath);
    EXPECT_EQ(f.config.accepted.size(), 1u);
}

// A repeat, and a command stopped by a gate, hand nothing over.
TEST(CommandProcessor, SkippedAndStoppedCommandsHandNothingOver)
{
    Fix f;
    f.commandSeq.last = 31;
    FakeReplyCommands reply{{ReplyCommand{31, DecodedCommand::setConfig(kTestConfigBytes, kTestConfigHash)},
                             ReplyCommand{32, DecodedCommand::ota(300'000'000, kTestImagePath)}}};
    f.power.mode = PowerMode::Depleted;
    f.processor.begin(reply);
    EXPECT_FALSE(f.processor.take().has_value());
    EXPECT_TRUE(f.config.accepted.empty());
    EXPECT_TRUE(f.ota.accepted.empty());
}

// begin() over an unfinished reply is the reader's bug: a contract violation;
// the second reply is not taken, the first goes on.
TEST(CommandProcessor, BeginOverAnUnfinishedReplyIsAViolation)
{
    Fix f;
    FakeReplyCommands first{stolenAt({5, 6})};
    FakeReplyCommands second{stolenAt({40})};
    f.processor.begin(first);
    ASSERT_TRUE(f.pass().has_value());
    f.processor.begin(second);
    EXPECT_EQ(f.faults.countContract(ContractViolationKind::BeginWhileBusy), 1);
    const std::optional<Event> e = f.pass();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 6u) << "the first reply did not go on";
    EXPECT_FALSE(f.pass().has_value());
    EXPECT_TRUE(second.decoded.empty());
    EXPECT_TRUE(f.processor.isIdle());

    // Idle again: the next reply is taken.
    f.processor.begin(second);
    EXPECT_EQ(f.faults.countContract(ContractViolationKind::BeginWhileBusy), 1);
    ASSERT_TRUE(f.pass().has_value());
}

// The port owns every command event, the refusal included, and nothing else.
TEST(CommandProcessor, OwnsTheCommandEventsOnly)
{
    Fix f;
    for (size_t i = 0; i < kEventTypeCount; ++i)
    {
        const auto t = static_cast<EventType>(i);
        const bool command = t == EventType::CmdStolen || t == EventType::CmdCloseIncident ||
                             t == EventType::CmdSetConfig || t == EventType::CmdOta ||
                             t == EventType::CmdCloseStolen || t == EventType::CmdRefused;
        EXPECT_EQ(f.processor.owns(t), command) << eventName(t);
    }
}

// The data handed over survive the next decode, which reuses the same storage:
// they were handed over at once, and the receiver copied them.
TEST(CommandProcessor, HandedOverDataSurviveTheNextDecode)
{
    Fix f;
    ScratchReplyCommands reply{4};
    f.processor.begin(reply);
    for (int i = 0; i < 4; ++i)
    {
        ASSERT_TRUE(f.pass().has_value());
    }
    EXPECT_FALSE(f.pass().has_value());
    ASSERT_EQ(f.config.accepted.size(), 2u);
    ASSERT_EQ(f.ota.accepted.size(), 2u);
    for (uint8_t k = 0; k < 2; ++k)
    {
        const uint8_t configIndex = static_cast<uint8_t>(2 * k);
        const uint8_t otaIndex = static_cast<uint8_t>(2 * k + 1);
        EXPECT_EQ(f.config.accepted[k].seq, 31u + configIndex);
        EXPECT_EQ(f.config.accepted[k].config, std::vector<uint8_t>(6, configIndex)) << "bytes overwritten";
        EXPECT_EQ(f.config.accepted[k].hash, ScratchReplyCommands::hashOf(configIndex));
        EXPECT_EQ(f.ota.accepted[k].seq, 31u + otaIndex);
        EXPECT_EQ(f.ota.accepted[k].limitUs, 1'000'000u * (otaIndex + 1));
        EXPECT_EQ(f.ota.accepted[k].imagePath, "/images/" + std::to_string(otaIndex) + ".bin") << "path overwritten";
    }
}

// The machine need not move L -- an ignored command in Setup does not: the
// processor still moves on to the next command and lets the reply go at its
// end.
TEST(CommandProcessor, MovesOnWhenLStaysWhereItWas)
{
    Fix f;
    FakeReplyCommands reply{stolenAt({5, 6})};
    f.processor.begin(reply);
    std::optional<Event> e = f.processor.take();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 5u);
    f.processor.delivered(*e);   // L stays 0
    e = f.processor.take();
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->cmdSeq(), 6u);
    f.processor.delivered(*e);
    EXPECT_FALSE(f.processor.take().has_value());
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_EQ(f.commandSeq.last, 0u);
}
