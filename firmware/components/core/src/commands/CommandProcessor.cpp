#include "core/commands/CommandProcessor.h"
#include "core/Diagnostics.h"
#include "core/loop/FaultKind.h"
#include "core/loop/Unreachable.h"

namespace ubisum {

CommandProcessor::CommandProcessor(const CommandProcessorDeps& d)
    : commandSeq_(d.commandSeq),
      powerMode_(d.powerMode),
      config_(d.config),
      ota_(d.ota),
      diagnostics_(d.diagnostics),
      faults_(d.faults)
{
}

void CommandProcessor::begin(IReplyCommands& commands)
{
    if (reply_ != nullptr)
    {
        // The reader broke its rule; the reply in work goes on.
        faults_.record(FaultKind::ContractViolation, static_cast<uint16_t>(ContractViolationKind::BeginWhileBusy));
        return;
    }
    reply_ = &commands;
    cursor_ = 0;
}

std::optional<Event> CommandProcessor::take()
{
    if (reply_ == nullptr)
        return std::nullopt;
    const CmdSeq last = commandSeq_.lastCmdSeq();
    skipRepeats(last);
    if (cursor_ == reply_->count())
        return releaseReply();
    if (powerMode_.powerMode() == PowerMode::Depleted)
        return stopInDepleted();
    if (ota_.isDrainingBeforeReboot())
        return releaseReply();
    const CmdSeq seq = reply_->seq(cursor_);
    const DecodedCommand command = reply_->decode(cursor_);
    stageCommandData(seq, command);
    return eventFor(seq, command);
}

bool CommandProcessor::owns(EventType t) const
{
    switch (t) {
        case EventType::CmdStolen:
        case EventType::CmdCloseIncident:
        case EventType::CmdSetConfig:
        case EventType::CmdOta:
        case EventType::CmdCloseStolen:
        case EventType::CmdRefused:
            return true;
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
            return false;
    }
    unreachable();
}

void CommandProcessor::delivered(const Event& /*e*/)
{
    ++cursor_;
}

// A number not above the last one taken is a repeat of a command the machine
// already has: no event, no answer. Compared in order, not for equality.
void CommandProcessor::skipRepeats(CmdSeq last)
{
    while (cursor_ < reply_->count() && reply_->seq(cursor_) <= last)
    {
        ++cursor_;
    }
}

// Nothing happens in Depleted: the rest of the reply is cleared and counted,
// the cloud repeats it after charging. Every command left is above the last
// one taken -- the repeats were skipped already.
std::optional<Event> CommandProcessor::stopInDepleted()
{
    for (uint8_t i = cursor_; i < reply_->count(); ++i)
    {
        diagnostics_.increment(Counter::CommandsInDepleted);
    }
    return releaseReply();
}

// The reply is no longer needed: the receive buffer is free.
std::optional<Event> CommandProcessor::releaseReply()
{
    reply_ = nullptr;
    cursor_ = 0;
    return std::nullopt;
}

// SET_CONFIG and OTA hand their data over first, under the command's number:
// the decoded body is valid only until the next decode, and the machine's cell
// reads the data by number. The other commands carry nothing to keep.
void CommandProcessor::stageCommandData(CmdSeq seq, const DecodedCommand& command)
{
    switch (command.kind()) {
        case CommandKind::SetConfig:
            config_.accept(seq, command.config(), command.configHash());
            return;
        case CommandKind::Ota:
            ota_.accept(seq, command.limitUs(), command.imagePath());
            return;
        case CommandKind::Stolen:
        case CommandKind::CloseIncident:
        case CommandKind::CloseStolen:
        case CommandKind::Refused:
            return;
    }
    unreachable();
}

// The machine's event for a decoded command; no side effects.
Event CommandProcessor::eventFor(CmdSeq seq, const DecodedCommand& command)
{
    switch (command.kind()) {
        case CommandKind::Stolen:
            return Event::createCommand(EventType::CmdStolen, seq);
        case CommandKind::CloseIncident:
            return Event::createCloseIncident(seq, command.incident());
        case CommandKind::CloseStolen:
            return Event::createCloseStolen(seq, command.incident());
        case CommandKind::SetConfig:
            return Event::createCommand(EventType::CmdSetConfig, seq);
        case CommandKind::Ota:
            return Event::createCommand(EventType::CmdOta, seq);
        case CommandKind::Refused:
            return Event::createRefused(seq, command.refusal());
    }
    unreachable();
}

} // namespace ubisum
