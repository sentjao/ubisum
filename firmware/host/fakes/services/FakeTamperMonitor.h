#pragma once
#include "CallJournal.h"
#include "core/ITamperMonitor.h"

namespace ubisum::fakes {

class FakeTamperMonitor : public ITamperMonitor {
public:
    explicit FakeTamperMonitor(CallJournal& j) : j_(j) {}
    void retireBrokenLoops() override { j_.add("retireBrokenLoops()"); }

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
