#pragma once
// The host device's control port (FW-55 b2, K-122): HTTP/1.1 on 127.0.0.1,
// one request per connection. Commands change the world (POST, the arguments
// in the query); GET /state answers the device's status as JSON. A reset or a
// power off is handed to `restart`, which does not return.
#include "PcWorld.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <thread>

namespace ubisum::hostdevice {

class ControlPort {
public:
    // `restart(reason)`: "software", "panic", "watchdog", "brownout" or
    // "power-off"; called after the answer is sent and the port is closed.
    ControlPort(const std::string& bind, uint16_t port, PcWorld& world, std::function<void(const std::string&)> restart);
    ~ControlPort();

    ControlPort(const ControlPort&) = delete;
    ControlPort& operator=(const ControlPort&) = delete;

private:
    struct Answer {
        int         code = 200;
        std::string body;
    };

    void   serve();
    Answer handle(const std::string& method, const std::string& path, const std::map<std::string, std::string>& query,
                  std::string& restartReason);
    Answer state() const;

    PcWorld&                                world_;
    std::function<void(const std::string&)> restart_;
    struct Socket;
    Socket*     listen_;
    std::thread thread_;
};

} // namespace ubisum::hostdevice
