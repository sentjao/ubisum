#pragma once
#include "core/loop/ITaskIdentity.h"

#include <functional>
#include <thread>

namespace ubisum::fakes {

// The real thread id: for multi-threaded tests.
class ThreadTaskIdentity : public ITaskIdentity {
public:
    TaskId current() const override {
        return static_cast<TaskId>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    }
};

} // namespace ubisum::fakes
