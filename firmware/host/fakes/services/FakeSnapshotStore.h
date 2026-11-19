#pragma once
#include "CallJournal.h"
#include "core/ISnapshotStore.h"
#include "core/LoadResult.h"
#include "core/MachineSnapshot.h"
#include "core/SnapshotPosition.h"
#include "core/Types.h"
#include "core/loop/FaultKind.h"
#include "core/loop/IFaultSink.h"
#include <cstddef>
#include <cstdint>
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
        if (fail)
        {
            recordWriteFailure();
            return false;
        }
        if (failNext > 0)
        {
            --failNext;
            recordWriteFailure();
            return false;
        }
        stored = s;
        ++writes;
        return true;
    }
    // As the store on the board: a record that cannot be read is recorded as
    // a lost snapshot with the store's code, then Failed.
    LoadResult<MachineSnapshot> load() override {
        if (onLoad)
        {
            onLoad();
        }
        if (loadError)
        {
            if (faults)
            {
                faults->record(FaultKind::SnapshotLost, static_cast<uint16_t>(*loadError));
            }
            return LoadResult<MachineSnapshot>::failed(*loadError);
        }
        if (!stored)
            return LoadResult<MachineSnapshot>::absent();
        return LoadResult<MachineSnapshot>::found(*stored);
    }

    std::optional<MachineSnapshot> stored;
    std::optional<int32_t> loadError;   // Set: the record cannot be read, with this code.
    IFaultSink* faults = nullptr;       // Where the store records its faults; none: not recorded.
    std::function<void()> onLoad;   // Optional: told on every load.
    int  writes = 0;
    bool fail = false;
    int  failNext = 0;  // The next N writes fail, then they succeed again.
    uint16_t writeError = 0x1105;   // The code a failed write records: ESP_ERR_NVS_NOT_ENOUGH_SPACE.

private:
    // As the store on the board: a failed write is recorded with its code.
    void recordWriteFailure()
    {
        if (faults)
        {
            faults->record(FaultKind::SnapshotNotWritten, writeError);
        }
    }

    CallJournal& j_;
};

} // namespace ubisum::fakes
