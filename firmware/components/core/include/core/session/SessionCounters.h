#pragma once
#include "core/ILog.h"
#include "core/session/SessionCounterData.h"
#include <cstdint>

namespace ubisum {

// The failed exchanges in a row, over a record that survives every reset but
// a power loss. A signed reply of the batch's own starts it again at 0; a
// failure without one adds 1. The session's task only.
class SessionCounters {
public:
    SessionCounters(SessionCounterData& record, ILog& log);

    // Once, before the first session: a record that is not valid reads as 0.
    void start();

    uint32_t failedOnNetworkInARow() const { return record_.failedOnNetworkInARow; }

    void signedAnswer();
    void failure();

private:
    bool isValid() const;
    void seal();

    SessionCounterData& record_;
    ILog&               log_;
};

} // namespace ubisum
