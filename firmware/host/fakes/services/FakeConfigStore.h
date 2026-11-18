#pragma once
#include "CallJournal.h"
#include "core/Config.h"
#include "core/IConfigStore.h"
#include "core/Types.h"

namespace ubisum::fakes {

class FakeConfigStore : public IConfigStore {
public:
    explicit FakeConfigStore(CallJournal& j) : j_(j) {}
    const MachineConfig& machine() const override { return config; }
    bool applyTrial(CmdSeq seq) override { j_.add("applyTrial(%u)", seq); return accept; }
    MachineConfig config;
    bool accept = true;

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
