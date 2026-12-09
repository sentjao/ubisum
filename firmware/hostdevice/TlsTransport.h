#pragma once
#include "protocol/session/ITransport.h"
#include <cstdint>
#include <string>
#include <vector>

namespace ubisum::hostdevice {

// One exchange as the modem makes it (FW-55 D2): HTTPS, TLS 1.2 only, one
// cipher suite (0xC02B, ECDHE-ECDSA-AES128-GCM-SHA256) on P-256, our root
// only, SNI; POST /batch with the COSE body; the modem's limits on both
// sides. A new connection for every exchange.
class TlsTransport : public session::ITransport {
public:
    static constexpr size_t kModemLimit = 4096;   // Request and reply, until measured.

    // `rootDer`: the one root the server's chain must end in.
    TlsTransport(std::string host, uint16_t port, std::vector<uint8_t> rootDer, uint32_t timeoutS);

    std::optional<size_t> exchange(OpToken token, std::span<const uint8_t> request, std::span<uint8_t> reply) override;

    // The last failure, for the log; empty after a success.
    const std::string& lastError() const { return lastError_; }

private:
    std::optional<size_t> fail(std::string why);

    std::string          host_;
    std::string          port_;
    std::vector<uint8_t> rootDer_;
    uint32_t             timeoutS_;
    std::string          lastError_;
};

} // namespace ubisum::hostdevice
