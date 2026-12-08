#pragma once
#include <array>
#include <cstdint>

namespace ubisum::envelope {

// A key's identifier: a GUID, 16 bytes in RFC 9562 order (the bytes as the
// text form reads left to right). The device's own equals its device_id.
using Kid = std::array<uint8_t, 16>;

} // namespace ubisum::envelope
