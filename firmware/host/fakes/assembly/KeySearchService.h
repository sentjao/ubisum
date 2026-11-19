#pragma once
#include "CallJournal.h"
#include "assembly/RigTime.h"
#include "core/IMovementAuthorization.h"
#include "core/Types.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/OpToken.h"
#include "core/loop/OperationKind.h"
#include "core/loop/ServiceStart.h"
#include "core/loop/ports/IKeySearchEvents.h"
#include <gtest/gtest.h>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>

namespace ubisum::fakes {

// The key search service: an ActivitySource (A4) behind the machine's
// IMovementAuthorization. The machine orders a search; the test answers for
// the service, and the answer is posted inside one KeySearch operation, before
// its end, as the base class guarantees. Calls are journaled like
// FakeAuthorization's.
class KeySearchService : public ActivitySource, public IMovementAuthorization {
public:
    static constexpr uint64_t kLimitUs = 60 * kAsmSec;

    KeySearchService(const ActivityDeps& deps, IOpLock& lock, IKeySearchEvents& port, CallJournal& j)
        : ActivitySource(deps, lock), port_(port), j_(j)
    {
    }

    // IMovementAuthorization
    void requestCheck(AuthOp op) override {
        j_.add("requestCheck(%u)", op);
        order_ = op;
    }
    void cancel(AuthOp op) override {
        j_.add("cancelCheck(%u)", op);
        if (order_ == op)
        {
            order_ = 0;
        }
        requestCancel();
    }

    // The machine's view: a search ordered and not cancelled or answered.
    AuthOp order() const { return order_; }

    std::function<void()> onStarted;   // Optional: told when the service starts.
    std::optional<ServiceStart> started;   // What its start told it.

    // The service answers the current order.
    void answerFound(KeyKind kind = KeyKind::Token, KeyId keyId = 7) {
        const AuthOp op = order_;
        ASSERT_NE(op, 0u) << "no key search ordered";
        runOperation(OperationKind::KeySearch, kLimitUs,
                     [&](OpToken) { port_.movementAllowed(op, kind, keyId); });
        order_ = 0;
    }
    void answerUnverifiable() {
        const AuthOp op = order_;
        ASSERT_NE(op, 0u) << "no key search ordered";
        runOperation(OperationKind::KeySearch, kLimitUs,
                     [&](OpToken) { port_.movementUnverifiable(op); });
        order_ = 0;
    }

    // Threaded rig: one KeySearch operation that stays open -- a radio scan
    // still winding down -- until release(). Runs on the caller's thread.
    void holdOperationOpen() {
        runOperation(OperationKind::KeySearch, kLimitUs, [&](OpToken) {
            std::unique_lock<std::mutex> g(m_);
            open_ = true;
            cv_.notify_all();
            cv_.wait(g, [&] { return released_; });
        });
    }
    void waitUntilOpen() {
        std::unique_lock<std::mutex> g(m_);
        cv_.wait(g, [&] { return open_; });
    }
    void release() {
        { std::lock_guard<std::mutex> g(m_); released_ = true; }
        cv_.notify_all();
    }

protected:
    void onStart(const ServiceStart& s) override {
        started = s;
        if (onStarted)
        {
            onStarted();
        }
    }

private:
    IKeySearchEvents& port_;
    CallJournal& j_;
    AuthOp       order_ = 0;

    std::mutex              m_;
    std::condition_variable cv_;
    bool open_ = false, released_ = false;
};

} // namespace ubisum::fakes
