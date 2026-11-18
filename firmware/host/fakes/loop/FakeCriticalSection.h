#pragma once
#include "core/loop/CriticalSection.h"

namespace ubisum::fakes {

class FakeCriticalSection : public ICriticalSection {
public:
    int depth = 0, maxDepth = 0;
    void enter() override { ++depth; if (depth > maxDepth) maxDepth = depth; }
    void exit() override { --depth; }
};

} // namespace ubisum::fakes
