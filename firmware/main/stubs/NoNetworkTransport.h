// Temporary: replaced by the modem's transport at the modem stage (M2).
#pragma once
#include "core/ILog.h"
#include "protocol/session/ITransport.h"

namespace ubisum {

// No network yet: every exchange fails at once, so the session ends and the
// retry ladder runs on the board before the modem exists.
class NoNetworkTransport : public session::ITransport {
public:
    explicit NoNetworkTransport(ILog& log) : log_(log) {}

    std::optional<size_t> exchange(OpToken, std::span<const uint8_t> request, std::span<uint8_t>) override
    {
        log_.info(kTag, "no network: a batch of %u bytes not sent", static_cast<unsigned>(request.size()));
        return std::nullopt;
    }

private:
    static constexpr const char* kTag = "transport";
    ILog& log_;
};

} // namespace ubisum
