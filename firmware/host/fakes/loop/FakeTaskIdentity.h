#pragma once
#include "core/loop/ITaskIdentity.h"

#include <atomic>

namespace ubisum::fakes {

// A settable "current task": single-threaded tests switch it by hand.
class FakeTaskIdentity : public ITaskIdentity {
public:
    std::atomic<TaskId> id{1};
    TaskId current() const override { return id.load(); }
};

} // namespace ubisum::fakes
