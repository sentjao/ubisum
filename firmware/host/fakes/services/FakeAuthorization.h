#pragma once
#include "CallJournal.h"
#include "core/IMovementAuthorization.h"
#include "core/Types.h"

namespace ubisum::fakes {

class FakeAuthorization : public IMovementAuthorization {
public:
    explicit FakeAuthorization(CallJournal& j) : j_(j) {}
    void requestCheck(AuthOp op) override { j_.add("requestCheck(%u)", op); active = op; }
    void cancel(AuthOp op) override {
        j_.add("cancelCheck(%u)", op);
        if (active == op) active = 0;
    }
    // For tests: a search the machine started and has not cancelled.
    bool isSearching() const { return active != 0; }
    AuthOp active = 0;

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
