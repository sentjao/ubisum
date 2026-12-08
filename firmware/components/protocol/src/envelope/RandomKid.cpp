#include "protocol/envelope/RandomKid.h"

namespace ubisum::envelope {

Kid RandomKid::fromRandom(Kid bytes)
{
    // The high four bits of byte 6: the version, 4.
    bytes[6] = static_cast<uint8_t>((bytes[6] & 0x0F) | 0x40);
    // The high two bits of byte 8: the variant, binary 10.
    bytes[8] = static_cast<uint8_t>((bytes[8] & 0x3F) | 0x80);
    return bytes;
}

} // namespace ubisum::envelope
