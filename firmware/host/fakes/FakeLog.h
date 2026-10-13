#pragma once
#include "core/ILog.h"
#include <string>
#include <vector>

namespace ubisum {

// Log that keeps lines in memory so a test can inspect them.
// Heap containers are fine here: fakes exist only in host tests.
class FakeLog : public ILog {
public:
    void info(const char* msg) override { lines.emplace_back(msg); }
    std::vector<std::string> lines;
};

} // namespace ubisum
