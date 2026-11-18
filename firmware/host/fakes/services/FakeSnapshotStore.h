#pragma once
#include "CallJournal.h"
#include "core/ISnapshotStore.h"
#include "core/MachineSnapshot.h"
#include "core/SnapshotPosition.h"
#include "core/Types.h"
#include <cstddef>
#include <functional>
#include <optional>
#include <string>

namespace ubisum::fakes {

inline std::string reasonsText(StateReasons r) {
    std::string s;
    for (size_t i = 0; i < kStateReasonCount; ++i) {
        const auto x = static_cast<StateReason>(i);
        if (!r.has(x)) continue;
        if (!s.empty()) s += ",";
        s += reasonName(x);
    }
    return "{" + s + "}";
}

class FakeSnapshotStore : public ISnapshotStore {
public:
    explicit FakeSnapshotStore(CallJournal& j) : j_(j) {}

    bool persist(const MachineSnapshot& s) override {
        if (s.position)
        {
            const SnapshotPosition& p = *s.position;
            j_.add("persist(%s/%s%s %s #%u cmd=%u)", stateName(p.state), movementName(p.movement),
                   p.powerMode == PowerMode::Depleted ? " Depleted" : "",
                   reasonsText(p.reasons).c_str(), p.incidentId, s.lastCmdSeq);
        }
        else
        {
            j_.add("persist(no position cmd=%u)", s.lastCmdSeq);
        }
        if (fail) return false;
        if (failNext > 0)
        {
            --failNext;
            return false;
        }
        stored = s;
        ++writes;
        return true;
    }
    std::optional<MachineSnapshot> load() override {
        if (onLoad)
        {
            onLoad();
        }
        return stored;
    }

    std::optional<MachineSnapshot> stored;
    std::function<void()> onLoad;   // Optional: told on every load.
    int  writes = 0;
    bool fail = false;
    int  failNext = 0;  // The next N writes fail, then they succeed again.

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
