#pragma once
#include "core/loop/ITimerSchedule.h"
#include "loop/Log.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace ubisum::fakes {

class FakeTimerLayout : public ITimerLayout {
public:
    explicit FakeTimerLayout(Log* log = nullptr) : log_(log) {}
    int calls = 0;
    std::function<void()> onLayout;
    std::optional<uint64_t> layoutDeadline;   // What nextLayoutDeadline() answers.
    std::optional<uint64_t> nextLayoutDeadline() const override
    {
        return layoutDeadline;
    }
    void layoutExpired() override
    {
        ++calls;
        if (log_)
        {
            log_->push_back("layout");
        }
        if (onLayout)
        {
            onLayout();
        }
    }
private:
    Log* log_;
};

} // namespace ubisum::fakes
