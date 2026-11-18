#pragma once
#include "core/IOtaIntake.h"
#include "core/Types.h"
#include "services/FakeOta.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ubisum::fakes {

// The update service as the board wires it: one object takes OTA's data from
// the command processor and answers the machine's cell with the limit kept
// under the command's number -- 0, an invalid limit, when there is none.
class UpdateService : public FakeOta, public IOtaIntake {
public:
    using FakeOta::FakeOta;

    struct Kept {
        CmdSeq      seq;
        uint64_t    limitUs;
        std::string imagePath;
    };
    std::optional<Kept>   kept;       // The one slot: the last data handed over.
    std::vector<Kept>     accepted;   // Every call.
    bool                  draining = false;
    std::function<void()> onAccept;   // Optional: told on every call.
    mutable std::vector<CmdSeq> limitLookups;   // Every updateLimitUs() call.

    uint64_t updateLimitUs(CmdSeq seq) const override
    {
        limitLookups.push_back(seq);
        if (!kept || kept->seq != seq)
            return 0;
        return kept->limitUs;
    }
    void accept(CmdSeq seq, uint64_t commandLimitUs, std::string_view imagePath) override
    {
        kept = Kept{seq, commandLimitUs, std::string(imagePath)};
        accepted.push_back(*kept);
        if (onAccept)
        {
            onAccept();
        }
    }
    bool isDrainingBeforeReboot() const override { return draining; }
};

} // namespace ubisum::fakes
