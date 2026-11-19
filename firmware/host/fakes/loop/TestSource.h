#pragma once
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/OpToken.h"
#include "core/loop/OperationKind.h"
#include "core/loop/ServiceStart.h"

#include <cstdint>
#include <utility>

namespace ubisum::fakes {

// A concrete ActivitySource for tests: runs a body as one operation; counts the
// hooks. The operation lock comes from outside and must be created before the
// source (P6): `HostLock lock; TestSource s{deps, lock};`.
class TestSource : public ActivitySource {
public:
    TestSource(const ActivityDeps& deps, ILock& lock)
        : ActivitySource(deps, lock)
    {
    }

    int startCount = 0, timeoutCount = 0, cancelOrderCount = 0;
    ServiceStart lastStart;   // What the last start told this source.
    OpToken       lastTimeoutToken;
    OperationKind lastTimeoutKind = OperationKind::KeySearch;

    // Runs one operation; the body gets the token.
    template <class Body>
    void run(OperationKind kind, uint64_t limitUs, Body&& body) {
        runOperation(kind, limitUs, std::forward<Body>(body));
    }
    bool isCancelRequested(OpToken t) const { return cancelRequested(t); }

protected:
    void onStart(const ServiceStart& s) override {
        ++startCount;
        lastStart = s;
    }
    void onOperationTimeout(OpToken t, OperationKind kind) override {
        ++timeoutCount; lastTimeoutToken = t; lastTimeoutKind = kind;
    }
    void onCancelPendingOrder() override { ++cancelOrderCount; }
};

} // namespace ubisum::fakes
