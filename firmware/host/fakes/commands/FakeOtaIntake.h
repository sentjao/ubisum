#pragma once
#include "core/IOtaIntake.h"
#include "core/Types.h"
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ubisum::fakes {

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

} // namespace ubisum::fakes
