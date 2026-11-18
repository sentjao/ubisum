// Temporary: removed when settings from the server land.
#pragma once
#include "core/Config.h"
#include "core/IConfigIntake.h"
#include "core/IConfigStore.h"

namespace ubisum {

// The defaults of the code; a new configuration is always refused.
class ConfigStoreStub : public IConfigStore, public IConfigIntake {
public:
    const MachineConfig& machine() const override { return config_; }
    bool applyTrial(CmdSeq) override { return false; }
    void accept(CmdSeq, std::span<const uint8_t>, const ConfigHash&) override {}

private:
    MachineConfig config_;
};

} // namespace ubisum
