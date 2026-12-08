#pragma once
#include <cstdint>

namespace ubisum::reply {

// What one exchange's reply ended in, as the session needs it.
enum class ReplyOutcome : uint8_t {
    Acknowledged,    // The batch's items are deleted; the session may go on.
    BatchRefused,    // A signed refusal of the batch: nothing deleted.
    Unverified,      // Class 1: origin unknown.
    NotThisBatch,    // Class 2: signed, about another batch or device.
    BreaksContract,  // Class 3: signed, our server's fault.
};

// A signed reply of the batch's own: the retry ladder's counter starts again
// at 0. Class 1 and 2 count as failures.
inline bool isSignedAnswer(ReplyOutcome outcome)
{
    return outcome == ReplyOutcome::Acknowledged || outcome == ReplyOutcome::BatchRefused
        || outcome == ReplyOutcome::BreaksContract;
}

} // namespace ubisum::reply
