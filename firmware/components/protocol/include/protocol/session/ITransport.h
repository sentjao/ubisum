#pragma once
#include "core/Interface.h"
#include "core/loop/OpToken.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::session {

// One exchange with the server: the request's bytes out, the reply's bytes
// in. The modem stage implements it over the modem's HTTP stack.
class ITransport : Interface {
public:
    virtual ~ITransport() = default;

    // The reply's length, written into `reply`; nothing on any failure - no
    // network, no connection, the reply time-out, not HTTP 200, a reply larger
    // than the buffer. Returns within the reply time-out and the connection's
    // own. Inside the session's operation only.
    virtual std::optional<size_t> exchange(OpToken token, std::span<const uint8_t> request, std::span<uint8_t> reply) = 0;
};

} // namespace ubisum::session
