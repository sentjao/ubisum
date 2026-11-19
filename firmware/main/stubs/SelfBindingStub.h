// Temporary: removed when the binding service lands.
#pragma once
#include "core/IBindingView.h"
#include "core/ILog.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/ServiceStart.h"
#include "core/loop/ports/IBindingEvents.h"
#include "platform/NvsBindingStore.h"

namespace ubisum {

// Binds the device by itself, as the binding service will after the owner's
// pairing: on the first start it stores "bound", then says so -- the real
// service's order, keys first, then the event. A new device leaves Setup for
// Guard by the ordinary cell. On a later start the record is there, and the
// binding is told again only on the recovery path, as the real service does;
// a wake that goes on where it slept hears nothing. Without it the device
// would sleep in Setup, which only the PMU line wakes, and that line is not
// set up yet. Erasing the flash makes it a new device again.
class SelfBindingStub : public ActivitySource, public IBindingView {
public:
    SelfBindingStub(const ActivityDeps& deps, IOpLock& lock, IBindingEvents& port, NvsBindingStore& store, ILog& log)
        : ActivitySource(deps, lock), port_(port), store_(store), log_(log)
    {
    }

    bool isBound() const override { return store_.isBound(); }

protected:
    void onStart(const ServiceStart& s) override
    {
        if (!store_.isBound())
        {
            store_.markBound();
            log_.info(kTag, "first start: bound now");
            port_.bindingComplete();
            return;
        }
        if (!s.recover)
            return;
        log_.info(kTag, "recovery path: binding told again");
        port_.bindingComplete();
    }

private:
    static constexpr const char* kTag = "binding";

    IBindingEvents&  port_;
    NvsBindingStore& store_;
    ILog&            log_;
};

} // namespace ubisum
