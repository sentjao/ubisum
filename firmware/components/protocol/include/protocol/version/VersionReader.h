#pragma once
#include <cstdint>
#include <span>

namespace ubisum::version {

// What the version probe found in a payload. A payload that does not decode
// is broken bytes, never a missing or foreign version: the structure of
// protobuf bytes is the same in every version.
struct ProbedVersion {
    enum class Kind : uint8_t {
        Set,           // the probe decodes; v below
        NotSet,        // the probe decodes; no v
        DoesNotDecode, // a broken field somewhere, before or after v
    };

    Kind     kind = Kind::DoesNotDecode;
    uint32_t v    = 0;  // Only with Set.
};

// Reads field 1, v, of any top-level message of any protocol version through
// VersionProbe: every other field is skipped, so the whole payload is walked.
// A probe that fails is never read as a version, its partly filled struct
// never used.
class VersionReader {
public:
    static ProbedVersion read(std::span<const uint8_t> payload);
};

} // namespace ubisum::version
