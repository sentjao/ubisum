#pragma once
// Protobuf bytes written by hand, field by field: the replies a test needs,
// broken ones included, without an encoder that would refuse to break them.
#include "SampleFiles.h"
#include <cstdint>

namespace ubisum::tests {

inline Bytes varint(uint64_t value)
{
    Bytes bytes;
    do
    {
        uint8_t byte = static_cast<uint8_t>(value & 0x7f);
        value >>= 7;
        if (value != 0)
            byte |= 0x80;
        bytes.push_back(byte);
    } while (value != 0);
    return bytes;
}

inline Bytes key(uint32_t tag, uint8_t wireType)
{
    return varint((static_cast<uint64_t>(tag) << 3) | wireType);
}

// A varint field.
inline Bytes uintField(uint32_t tag, uint64_t value)
{
    return concat({key(tag, 0), varint(value)});
}

// An int64 field: a negative value is its 10-byte two's complement.
inline Bytes intField(uint32_t tag, int64_t value)
{
    return uintField(tag, static_cast<uint64_t>(value));
}

// A length-delimited field.
inline Bytes lenField(uint32_t tag, const Bytes& content)
{
    return concat({key(tag, 2), varint(content.size()), content});
}

} // namespace ubisum::tests
