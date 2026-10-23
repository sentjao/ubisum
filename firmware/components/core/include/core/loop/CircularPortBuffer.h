#pragma once
#include "core/loop/IFaultSink.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IWakeSignal.h"
#include <etl/circular_buffer.h>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ubisum {

// What a replaced (overflowed) event means for a port (decision J12).
enum class PortKind : uint8_t {
    State,    // The event carries the source's current state: a newer one
              // replacing an older one is normal (a bouncing connector). Quiet.
    Message,  // The event is a separate fact ("one request -- one answer", a
              // command): a replacement means the source sent the next one
              // before the loop took the last -- a source bug, SourceLimit.
};

// The buffer of one port: a circular buffer of capacity N under the port's
// short lock (event loop spec 9.1, 9.2; decisions I1, J12, J15).
//
//   N = 1  -- a mailbox: the new event replaces the old one (like FreeRTOS
//             xQueueOverwrite).
//   N > 1  -- on overflow the OLDEST event of this port is pushed out.
//
// Other ports are never touched: the last fact always arrives. The storage is
// etl::circular_buffer (ETL): fixed capacity, no heap, push() on a full buffer
// overwrites the oldest, and T needs no default constructor (raw storage).
// What this class adds is the port contract (spec 9.2):
//   source: under the lock put (full -> the oldest is pushed out, remember it);
//           release; THEN record SourceLimit (Message ports only) and ring().
//   loop:   under the lock copy the event out and free the cell; release; then
//           handle() it.
template <class T, size_t N, PortKind Kind>
class CircularPortBuffer {
    static_assert(N >= 1, "a port holds at least one event");

public:
    CircularPortBuffer(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults)
        : lock_(lock), wake_(wake), faults_(faults) {}

    CircularPortBuffer(const CircularPortBuffer&) = delete;
    CircularPortBuffer& operator=(const CircularPortBuffer&) = delete;

    // Source path. Never waits. faultDetail is the SourceLimit detail (the
    // event type for Event ports, spec 12.6).
    void post(const T& v, uint16_t faultDetail) {
        bool replaced = false;
        {
            PortGuard g(lock_);
            replaced = cells_.full();  // push() then pushes the oldest out
            cells_.push(v);
        }
        if constexpr (Kind == PortKind::Message) {
            if (replaced) faults_.record(FaultKind::SourceLimit, faultDetail);  // Outside the lock.
        } else {
            (void)replaced;
            (void)faultDetail;
        }
        wake_.ring();  // After the lock is released (spec 5.1 rule 1).
    }

    // Loop path: take the oldest event.
    std::optional<T> take() {
        PortGuard g(lock_);
        if (cells_.empty()) return std::nullopt;
        std::optional<T> v = cells_.front();
        cells_.pop();
        return v;
    }

    bool nonEmpty() const {
        PortGuard g(lock_);
        return !cells_.empty();
    }

    size_t size() const {
        PortGuard g(lock_);
        return cells_.size();
    }

private:
    IPortLock&   lock_;
    IWakeSignal& wake_;
    IFaultSink&  faults_;

    etl::circular_buffer<T, N> cells_;  // Under lock_.
};

} // namespace ubisum
