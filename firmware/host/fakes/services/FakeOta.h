#pragma once
#include "CallJournal.h"
#include "core/IOta.h"
#include "core/Types.h"
#include <cstdint>

namespace ubisum::fakes {

class FakeOta : public IOta {
public:
    explicit FakeOta(CallJournal& j) : j_(j) {}
    uint64_t updateLimitUs(CmdSeq) const override { return limitUs; }
    void startUpdate(CmdSeq seq) override { j_.add("startUpdate(%u)", seq); }
    void abortUpdate() override { j_.add("abortUpdate()"); }
    void reboot() override { j_.add("reboot()"); }
    uint64_t limitUs = 5ULL * 60 * 1'000'000;

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
