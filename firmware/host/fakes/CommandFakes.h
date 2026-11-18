#pragma once
// Fakes around the command processor: a reply's commands, the machine's two
// read-only views, the two intakes, and the reply delivery of the loop's pass.
#include "LoopFakes.h"
#include "core/Event.h"
#include "core/ICommandSeqView.h"
#include "core/IConfigIntake.h"
#include "core/IOtaIntake.h"
#include "core/IPowerModeView.h"
#include "core/commands/DecodedCommand.h"
#include "core/commands/ICommandIntake.h"
#include "core/commands/IReplyCommands.h"
#include "core/loop/IReplyDelivery.h"
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ubisum {

// The data a test's SET_CONFIG and OTA point to: static, so they outlive any
// decode.
inline constexpr std::array<uint8_t, 4> kTestConfigBytes{0xC0, 0xF1, 0x60, 0x01};
inline constexpr ConfigHash kTestConfigHash{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
inline constexpr std::string_view kTestImagePath = "/images/ubisum-2.bin";

// A command as the reply reader would decode it, for the command events a test
// names: SET_CONFIG with the test's bytes, OTA with the given limit.
inline DecodedCommand decodedFrom(const Event& e, uint64_t otaLimitUs)
{
    switch (e.type()) {
        case EventType::CmdStolen:        return DecodedCommand::stolen();
        case EventType::CmdCloseIncident: return DecodedCommand::closeIncident(e.incidentId());
        case EventType::CmdCloseStolen:   return DecodedCommand::closeStolen(e.incidentId());
        case EventType::CmdSetConfig:     return DecodedCommand::setConfig(kTestConfigBytes, kTestConfigHash);
        case EventType::CmdOta:           return DecodedCommand::ota(otaLimitUs, kTestImagePath);
        case EventType::CmdRefused:       return DecodedCommand::refused(e.refusal());
        case EventType::BindingComplete:
        case EventType::MotionStarted:
        case EventType::MotionStopped:
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
        case EventType::TamperA:
        case EventType::TamperB:
        case EventType::Timer:
        case EventType::BatteryReserve:
        case EventType::BatteryRecovered:
        case EventType::OtaFinished:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
        case EventType::FaultRecorded:
            break;
    }
    ADD_FAILURE() << eventName(e.type()) << " is not a command";
    return DecodedCommand::stolen();
}

// One command of a scripted reply.
struct ReplyCommand {
    CmdSeq         seq;
    DecodedCommand command;
};

// A reply's commands, scripted. Counts what the processor asked for.
class FakeReplyCommands : public IReplyCommands {
public:
    FakeReplyCommands() = default;
    explicit FakeReplyCommands(std::vector<ReplyCommand> c) : commands(std::move(c)) {}

    std::vector<ReplyCommand> commands;
    std::vector<uint8_t>      decoded;     // The indexes decode() was asked for, in order.
    mutable int               reads = 0;   // Calls of count() and seq().

    uint8_t count() const override
    {
        ++reads;
        return static_cast<uint8_t>(commands.size());
    }
    CmdSeq seq(uint8_t index) const override
    {
        ++reads;
        return commands.at(index).seq;
    }
    DecodedCommand decode(uint8_t index) override
    {
        decoded.push_back(index);
        return commands.at(index).command;
    }
};

class FakeCommandSeqView : public ICommandSeqView {
public:
    CmdSeq last = 0;
    CmdSeq lastCmdSeq() const override { return last; }
};

class FakePowerModeView : public IPowerModeView {
public:
    PowerMode mode = PowerMode::Normal;
    PowerMode powerMode() const override { return mode; }
};

// SET_CONFIG's data as the configuration store got them: copied.
class FakeConfigIntake : public IConfigIntake {
public:
    struct Accepted {
        CmdSeq               seq;
        std::vector<uint8_t> config;
        ConfigHash           hash;
    };
    std::vector<Accepted> accepted;
    std::function<void()> onAccept;   // Optional: told on every call.

    void accept(CmdSeq seq, std::span<const uint8_t> config, const ConfigHash& hash) override
    {
        accepted.push_back(Accepted{seq, std::vector<uint8_t>(config.begin(), config.end()), hash});
        if (onAccept)
        {
            onAccept();
        }
    }
};

// OTA's data as the update service got them, and its drain before the reboot.
class FakeOtaIntake : public IOtaIntake {
public:
    struct Accepted {
        CmdSeq      seq;
        uint64_t    limitUs;
        std::string imagePath;
    };
    std::vector<Accepted> accepted;
    bool draining = false;
    std::function<void()> onAccept;   // Optional: told on every call.

    void accept(CmdSeq seq, uint64_t limitUs, std::string_view imagePath) override
    {
        accepted.push_back(Accepted{seq, limitUs, std::string(imagePath)});
        if (onAccept)
        {
            onAccept();
        }
    }
    bool isDrainingBeforeReboot() const override { return draining; }
};

// The command processor seen from the reply reader: free or not, and what it
// was handed.
class FakeCommandIntake : public ICommandIntake {
public:
    bool idle = true;
    int  begins = 0;
    bool isIdle() const override { return idle; }
    void begin(IReplyCommands&) override { ++begins; }
};

// The reply delivery of the loop's pass, scripted: the replies waiting in the
// receive buffer, one at a time. An idle processor gets the next one, as the
// protocol would hand it over after the clock, the acknowledgement and the
// fault acknowledgement.
class ScriptedReplyDelivery : public IReplyDelivery {
public:
    explicit ScriptedReplyDelivery(Log* log = nullptr) : log_(log) {}

    std::deque<std::vector<ReplyCommand>> waiting;
    FakeReplyCommands current;   // The reply handed over last.
    int steps = 0;

    void step(uint64_t, ICommandIntake& commands) override
    {
        ++steps;
        if (log_)
        {
            log_->push_back("step");
        }
        if (waiting.empty() || !commands.isIdle())
            return;
        current.commands = std::move(waiting.front());
        current.decoded.clear();
        current.reads = 0;
        waiting.pop_front();
        commands.begin(current);
    }

private:
    Log* log_;
};

} // namespace ubisum
