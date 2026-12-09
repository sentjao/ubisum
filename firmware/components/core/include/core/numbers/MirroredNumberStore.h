#pragma once
#include "core/ILog.h"
#include "core/loop/IFaultSink.h"
#include "core/numbers/INumberStore.h"
#include "core/numbers/NumberMirrorData.h"
#include <cstdint>

namespace ubisum {

// The number store with a second copy in RAM that outlives resets. The
// numbers only grow, so a load answers the larger of the two valid copies,
// and a save writes the copy before the store. An unreadable store with a
// copy still numbers; each unreadable kind is reported as StorageReadFailed.
class MirroredNumberStore : public INumberStore {
public:
    MirroredNumberStore(INumberStore& store, NumberMirrorData& mirror, ILog& log);

    // At every start, before the first load: a copy of another layout, or
    // garbage after a power loss, becomes an empty one.
    void start();

    LoadOutcome load(NumberKind kind, uint32_t& value) override;
    bool        save(NumberKind kind, uint32_t value) override;

    // Once the fault record can take them: a StorageReadFailed for each kind
    // the store could not read since the start.
    void reportFailures(IFaultSink& faults);

private:
    bool isValid() const;
    void seal();

    INumberStore&     store_;
    NumberMirrorData& mirror_;
    ILog&             log_;
    uint8_t           failedKinds_ = 0;
};

} // namespace ubisum
