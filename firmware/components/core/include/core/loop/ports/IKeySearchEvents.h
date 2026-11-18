#pragma once
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// One request, one answer: the answer to an older request is a source bug.
class IKeySearchEvents : Interface {
public:
    virtual ~IKeySearchEvents() = default;
    virtual void movementAllowed(AuthOp op, KeyKind kind, KeyId keyId) = 0;
    virtual void movementUnverifiable(AuthOp op) = 0;
};

} // namespace ubisum
