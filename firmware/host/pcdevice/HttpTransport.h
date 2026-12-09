#pragma once
#include "protocol/session/ITransport.h"
#include <cstdint>
#include <string>

namespace ubisum::pcdevice {

// One exchange over plain HTTP/1.1 on the PC: POST /batch with the COSE body,
// a new connection each time. For the PC device against a test server only:
// no TLS, no name lookup beyond the system's, no keep-alive. The board's
// transports (Wi-Fi, the modem) come with their own stages.
class HttpTransport : public session::ITransport {
public:
    HttpTransport(std::string host, uint16_t port, uint32_t timeoutS);
    ~HttpTransport() override;

    std::optional<size_t> exchange(OpToken token, std::span<const uint8_t> request, std::span<uint8_t> reply) override;

    // The last failure, for the log; empty after a success.
    const std::string& lastError() const { return lastError_; }

private:
    std::optional<size_t> fail(const std::string& why);

    std::string host_;
    uint16_t    port_;
    uint32_t    timeoutS_;
    std::string lastError_;
};

} // namespace ubisum::pcdevice
