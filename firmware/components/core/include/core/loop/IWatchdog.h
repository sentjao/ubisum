#pragma once
#include "core/Interface.h"

namespace ubisum {

// The task watchdog, acting on the calling task (on the board the loop task).
// subscribe/unsubscribe are idempotent in the RAII wrapper. Only the event
// loop uses it (event loop spec section 5.4, 12.1).
class IWatchdog : Interface {
public:
    virtual ~IWatchdog() = default;
    virtual void subscribe() = 0;
    virtual void unsubscribe() = 0;
    virtual void feed() = 0;
};

// RAII subscription held as a local in runUntilSleep(): the destructor
// unsubscribes on any exit path, and subscribe()/unsubscribe() are idempotent
// so a run of events makes no repeated ESP-IDF calls (decision F10).
class WatchdogSubscription {
public:
    explicit WatchdogSubscription(IWatchdog& wd) : wd_(wd) {}
    ~WatchdogSubscription() { unsubscribe(); }

    WatchdogSubscription(const WatchdogSubscription&) = delete;
    WatchdogSubscription& operator=(const WatchdogSubscription&) = delete;

    void subscribe() {
        if (!subscribed_) { wd_.subscribe(); subscribed_ = true; }
    }
    void unsubscribe() {
        if (subscribed_) { wd_.unsubscribe(); subscribed_ = false; }
    }

private:
    IWatchdog& wd_;
    bool       subscribed_ = false;
};

} // namespace ubisum
