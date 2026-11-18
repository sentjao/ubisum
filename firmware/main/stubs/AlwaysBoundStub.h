// Temporary: removed when the binding service lands.
#pragma once
#include "core/loop/ActivitySource.h"
#include "core/loop/ports/IBindingEvents.h"

namespace ubisum {

// The device is always bound: on every start this source says so, as the real
// binding service does on the recovery path. A new device leaves Setup for
// Guard by the ordinary cell; after that the event is ignored outside Setup.
// Without it the device would sleep in Setup, which only the PMU line wakes,
// and that line is not set up yet. It does not bring the device out of
// Depleted.
class AlwaysBoundStub : public ActivitySource {
public:
    AlwaysBoundStub(const ActivityDeps& deps, IOpLock& lock, IBindingEvents& port)
        : ActivitySource(deps, lock), port_(port)
    {
    }

protected:
    void onStart() override { port_.bindingComplete(); }

private:
    IBindingEvents& port_;
};

} // namespace ubisum
