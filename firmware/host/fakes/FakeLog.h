#pragma once
#include "core/ILog.h"
#include <string>
#include <vector>

namespace ubisum {

// Лог, который копит строки в памяти — тест может их проверить.
class FakeLog : public ILog {
public:
    void info(const char* msg) override { lines.emplace_back(msg); }
    std::vector<std::string> lines;
};

} // namespace ubisum
