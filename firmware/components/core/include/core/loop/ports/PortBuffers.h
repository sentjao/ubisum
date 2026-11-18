#pragma once
#include "core/Event.h"
#include "core/loop/CircularPortBuffer.h"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ubisum {

namespace detail {

template <size_t N, PortKind Kind>
using EventBuffer = CircularPortBuffer<Event, N, Kind>;

// A replaced message is recorded with the event type as its detail.
template <size_t N, PortKind Kind>
void put(EventBuffer<N, Kind>& buffer, const Event& e)
{
    buffer.post(e, static_cast<uint16_t>(e.type()));
}

// Two buffers of one port, taken in turn: after one gives an event, the other
// is asked first next time. Called by the loop task only.
template <class A, class B>
std::optional<Event> takeInTurn(A& a, B& b, bool& bFirst)
{
    std::optional<Event> e;
    if (bFirst)
    {
        e = b.take();
    }
    else
    {
        e = a.take();
    }
    if (e)
    {
        bFirst = !bFirst;
        return e;
    }
    if (bFirst)
        return a.take();
    return b.take();
}

} // namespace detail

} // namespace ubisum
