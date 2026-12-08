#pragma once
#include <pb_decode.h>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ubisum::reply {

// Where a stream nanopb hands a callback lies. Only a length-delimited field
// is a window into the payload; for any other wire type nanopb copies the
// raw value into a buffer on its own stack, and a place recorded there would
// dangle once it returns. So a callback first checks that its stream lies
// inside the payload.
class PayloadWindow {
public:
    explicit PayloadWindow(std::span<const uint8_t> payload);

    // The stream reads bytes of the payload, and all its bytes lie inside it.
    bool contains(const pb_istream_t& stream) const;

    // Where the stream's next byte lies, from the payload's start; only for a
    // stream the window contains.
    size_t offsetOf(const pb_istream_t& stream) const;

private:
    std::span<const uint8_t> payload_;
};

} // namespace ubisum::reply
