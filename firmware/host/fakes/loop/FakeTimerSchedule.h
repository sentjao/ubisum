#pragma once
#include "core/loop/ITimerSchedule.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace ubisum::fakes {

class FakeTimerSchedule : public ITimerSchedule {
public:
    std::optional<uint64_t> next;
    std::function<void()> onRead;   // runs on each read (e.g. arm "late")
    std::optional<uint64_t> nextDeadline() const override {
        if (onRead) onRead();
        return next;
    }
};

} // namespace ubisum::fakes
