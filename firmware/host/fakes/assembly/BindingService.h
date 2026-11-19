#pragma once
#include "core/IBindingView.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/ServiceStart.h"
#include "core/loop/ports/IBindingEvents.h"
#include <optional>

namespace ubisum::fakes {

// The binding service as the core sees it: whether a binding is kept (a flag
// in the World's NVS), and, on the recovery path with a kept binding, the
// binding told again. It never binds by itself: a test binds through the
// port, and sets the flag when the binding should be kept.
class BindingService : public ActivitySource, public IBindingView {
public:
    BindingService(const ActivityDeps& deps, IOpLock& lock, IBindingEvents& port, const bool& kept)
        : ActivitySource(deps, lock), port_(port), kept_(kept)
    {
    }

    bool isBound() const override { return kept_; }

    std::optional<ServiceStart> started;   // What its start told it.
    int toldAgain = 0;                     // Bindings told again at a start.

protected:
    void onStart(const ServiceStart& s) override
    {
        started = s;
        if (!s.recover || !kept_)
            return;
        ++toldAgain;
        port_.bindingComplete();
    }

private:
    IBindingEvents& port_;
    const bool&     kept_;
};

} // namespace ubisum::fakes
