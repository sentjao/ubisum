#pragma once
#include "core/IConfigIntake.h"
#include "core/Types.h"
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace ubisum::fakes {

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

} // namespace ubisum::fakes
