#pragma once
#include "core/loop/IRadioPower.h"
#include "loop/Log.h"

namespace ubisum::fakes {

class FakeRadioPower : public IRadioPower {
public:
    explicit FakeRadioPower(Log* log = nullptr) : log_(log) {}
    int forceOffCount = 0;
    void forceOff() override { ++forceOffCount; if (log_) log_->push_back("forceOff"); }
private:
    Log* log_;
};

} // namespace ubisum::fakes
