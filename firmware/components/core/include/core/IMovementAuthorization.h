#pragma once
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// The key search service: token and phone branches at once (HLD section 10).
// The result comes back as an event carrying the same AuthOp:
// MovementAllowed(op, kind, keyId) or MovementUnverifiable(op).
class IMovementAuthorization : Interface {
public:
    virtual ~IMovementAuthorization() = default;

    virtual void requestCheck(AuthOp op) = 0;

    // Stops the search; a late answer is dropped by its stale number.
    virtual void cancel(AuthOp op) = 0;

    // For the scheduler: no deep sleep while searching.
    virtual bool isKeySearchActive() const = 0;
};

} // namespace ubisum
