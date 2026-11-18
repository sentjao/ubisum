#pragma once
#include "core/loop/IWatchdog.h"
#include "loop/Log.h"

namespace ubisum::fakes {

class FakeWatchdog : public IWatchdog {
public:
    explicit FakeWatchdog(Log* log = nullptr) : log_(log) {}
    int subscribeCount = 0, unsubscribeCount = 0, feedCount = 0;
    bool subscribed = false;
    void subscribe() override { ++subscribeCount; subscribed = true; }
    void unsubscribe() override { ++unsubscribeCount; subscribed = false; }
    void feed() override { ++feedCount; if (log_) log_->push_back("feed"); }
private:
    Log* log_;
};

} // namespace ubisum::fakes
