#pragma once
#include "core/Event.h"
#include "core/ICommandSeqView.h"
#include "core/IConfigIntake.h"
#include "core/IDiagnostics.h"
#include "core/IOtaIntake.h"
#include "core/IPowerModeView.h"
#include "core/commands/ICommandIntake.h"
#include "core/commands/IReplyCommands.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPorts.h"
#include <cstdint>
#include <optional>

namespace ubisum {

struct CommandProcessorDeps {
    const ICommandSeqView& commandSeq;
    const IPowerModeView&  powerMode;
    IConfigIntake&         config;
    IOtaIntake&            ota;
    IDiagnostics&          diagnostics;
    IFaultSink&            faults;
};

// The loop's command port. Nothing is put into it: the loop takes the commands
// of a reply from it, one per pass, like the events of any other port. Runs on
// the loop task only, so it needs no lock.
//
// The loop's order of calls tells it that a command was handled: take() hands
// one out, the machine handles it, delivered() moves on. What the machine did
// with it is not the processor's business. C#: an IEnumerable with yield
// return, one MoveNext() per pass.
//
// take() is the only place that checks the reply and lets it go: the next
// command is judged against the state at that moment, after the previous one
// was handled and after whatever other events came between.
class CommandProcessor : public IEventPort, public ICommandIntake {
public:
    explicit CommandProcessor(const CommandProcessorDeps& d);

    CommandProcessor(const CommandProcessor&) = delete;
    CommandProcessor& operator=(const CommandProcessor&) = delete;

    // --- ICommandIntake: the reply reader's view ---

    bool isIdle() const override { return reply_ == nullptr; }
    void begin(IReplyCommands& commands) override;

    // --- IEventPort: the loop's view ---

    // The next command as the machine's event, or nothing when the reply ends
    // here: no command left, or a gate closed. Either end lets the reply go.
    std::optional<Event> take() override;
    bool nonEmpty() const override { return reply_ != nullptr; }
    bool owns(EventType t) const override;
    // After handle(), whatever the cell did with the command: only moves on.
    void delivered(const Event& e) override;

private:
    void skipRepeats(CmdSeq last);
    std::optional<Event> stopInDepleted();
    std::optional<Event> releaseReply();
    void stageCommandData(CmdSeq seq, const DecodedCommand& command);
    static Event eventFor(CmdSeq seq, const DecodedCommand& command);

    const ICommandSeqView& commandSeq_;
    const IPowerModeView&  powerMode_;
    IConfigIntake&         config_;
    IOtaIntake&            ota_;
    IDiagnostics&          diagnostics_;
    IFaultSink&            faults_;

    IReplyCommands* reply_ = nullptr;   // The reply held; none when idle.
    uint8_t         cursor_ = 0;        // The next command of the reply.
};

} // namespace ubisum
