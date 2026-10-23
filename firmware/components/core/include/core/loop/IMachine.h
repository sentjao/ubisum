#pragma once
#include "core/Event.h"
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// The loop's view of the state machine. The real StateMachine implements it
// once part II lands with the new timer model; tests use a fake. Kept narrow:
// the loop hands events in and reads the axes, nothing else.
class IMachine : Interface {
public:
    virtual ~IMachine() = default;

    virtual void handle(const Event& e) = 0;

    virtual State     state() const = 0;
    virtual Movement  movement() const = 0;
    virtual PowerMode powerMode() const = 0;

    // The insurance snapshot: writes only if the snapshot changed (F4, F17).
    virtual void persistIfChanged() = 0;
};

} // namespace ubisum
