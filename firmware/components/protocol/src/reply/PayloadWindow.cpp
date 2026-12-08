#include "protocol/reply/PayloadWindow.h"

namespace ubisum::reply {

PayloadWindow::PayloadWindow(std::span<const uint8_t> payload)
    : payload_(payload)
{
}

bool PayloadWindow::contains(const pb_istream_t& stream) const
{
    const auto* next  = static_cast<const uint8_t*>(stream.state);
    const auto* begin = payload_.data();
    const auto* end   = payload_.data() + payload_.size();
    // Pointers into another buffer are compared as addresses, never subtracted.
    const auto nextAddress  = reinterpret_cast<uintptr_t>(next);
    const auto beginAddress = reinterpret_cast<uintptr_t>(begin);
    const auto endAddress   = reinterpret_cast<uintptr_t>(end);
    if (nextAddress < beginAddress || nextAddress > endAddress)
        return false;
    return stream.bytes_left <= endAddress - nextAddress;
}

size_t PayloadWindow::offsetOf(const pb_istream_t& stream) const
{
    return static_cast<size_t>(static_cast<const uint8_t*>(stream.state) - payload_.data());
}

} // namespace ubisum::reply
