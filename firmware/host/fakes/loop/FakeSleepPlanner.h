#pragma once
#include "core/loop/ISleepPlanner.h"
#include "core/loop/SleepPlan.h"
#include "loop/Log.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace ubisum::fakes {

// A scriptable planner for the EventLoop mechanics tests: returns `result`
// and records how often it was asked. The real planners are tested on their
// own.
class FakeSleepPlanner : public ISleepPlanner {
public:
    std::optional<SleepPlan> result;               // returned once the script is empty
    std::deque<std::optional<SleepPlan>> script;   // one scripted answer per call, in order
    std::optional<uint64_t>  timeout;
    int planCount = 0, timeoutCount = 0;
    Log*        log = nullptr;   // Optional: each plan() call as "<name>.plan".
    std::string name;
    std::optional<SleepPlan> plan(uint64_t) override {
        ++planCount;
        if (log)
        {
            log->push_back(name + ".plan");
        }
        if (!script.empty()) { auto r = script.front(); script.pop_front(); return r; }
        return result;
    }
    std::optional<uint64_t> nextCheckTimeout(uint64_t) override { ++timeoutCount; return timeout; }
};

} // namespace ubisum::fakes
