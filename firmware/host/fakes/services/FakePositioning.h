#pragma once
#include "CallJournal.h"
#include "core/IPositioning.h"

namespace ubisum::fakes {

class FakePositioning : public IPositioning {
public:
    explicit FakePositioning(CallJournal& j) : j_(j) {}
    void captureParkingPoint() override { j_.add("captureParkingPoint()"); }
    void requestTrackPoint() override { j_.add("requestTrackPoint()"); }
    void cancel() override { j_.add("cancelPositioning()"); }

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
