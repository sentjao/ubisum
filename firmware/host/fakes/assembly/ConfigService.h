#pragma once
#include "core/IConfigIntake.h"
#include "core/Types.h"
#include "services/FakeConfigStore.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace ubisum::fakes {

// The configuration store as the board wires it: one object takes SET_CONFIG's
// data from the command processor and answers the machine's cell. A trial
// succeeds only for data kept under the same command number.
class ConfigService : public FakeConfigStore, public IConfigIntake {
public:
    using FakeConfigStore::FakeConfigStore;

    struct Kept {
        CmdSeq               seq;
        std::vector<uint8_t> config;
        ConfigHash           hash;
    };
    std::optional<Kept>   kept;       // The one slot: the last data handed over.
    std::vector<Kept>     accepted;   // Every call.
    std::function<void()> onAccept;   // Optional: told on every call.

    void accept(CmdSeq seq, std::span<const uint8_t> bytes, const ConfigHash& hash) override
    {
        kept = Kept{seq, std::vector<uint8_t>(bytes.begin(), bytes.end()), hash};
        accepted.push_back(*kept);
        if (onAccept)
        {
            onAccept();
        }
    }
    bool applyTrial(CmdSeq seq) override
    {
        const bool settled = FakeConfigStore::applyTrial(seq);
        return settled && kept && kept->seq == seq;
    }
};

} // namespace ubisum::fakes
