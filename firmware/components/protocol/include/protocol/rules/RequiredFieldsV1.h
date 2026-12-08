#pragma once
#include "protocol.pb.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::rules {

// How a rule is met.
enum class RequiredKind : uint8_t {
    Present,       // The field is set.
    NonEmpty,      // The repeated field holds at least one value.
    Oneof,         // The oneof holding the named member has a branch set.
    AtLeastOneOf,  // At least one of the named fields is set.
    ExactlyOneOf,  // Exactly one of the named fields is set.
};

// One rule of the v1 required-field table: a field (or a group of fields) of
// one message that the purpose needs. 0 ends the list of tags.
struct RequiredRule {
    const pb_msgdesc_t*      message;
    RequiredKind             kind;
    std::array<pb_size_t, 3> tags;
};

// The rule a message broke, and the message it lies in.
struct MissingField {
    const pb_msgdesc_t* message;
    RequiredRule        rule;
};

// The v1 required-field table as data, one rule per row, for the validators,
// their tests and the writers' asserts. Only "needed for the purpose": a
// field set exactly when another value says so is a cross-field rule,
// checked by its own code; an item's incident number by its type is one too.
// The callback lists (a batch's items, a reply's commands and fault_ack) are
// not walked: their elements are checked one at a time, as they are written
// or read.
class RequiredFieldsV1 {
public:
    RequiredFieldsV1() = delete;

    static std::span<const RequiredRule> rules();

    // The first rule broken anywhere in the message, its nested messages
    // included; nothing when every rule holds.
    static std::optional<MissingField> firstMissing(const pb_msgdesc_t* message, const void* data);
};

} // namespace ubisum::rules
