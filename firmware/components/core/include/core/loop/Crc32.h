#pragma once
#include <cstddef>
#include <cstdint>

namespace ubisum {

// Plain CRC-32 (IEEE), computed byte by byte. Used to tell a real record in
// RTC-no-init memory from garbage after a power loss (decision F11, G7). Small
// and dependency-free; speed does not matter here.
inline uint32_t crc32(const void* data, size_t len) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (~(crc & 1u) + 1u));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

} // namespace ubisum
