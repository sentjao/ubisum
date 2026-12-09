#include "ControlPort.h"
#include "core/Types.h"
#include <mbedtls/net_sockets.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace ubisum::hostdevice {

struct ControlPort::Socket {
    mbedtls_net_context net;
};

namespace {

std::map<std::string, std::string> parseQuery(const std::string& text)
{
    std::map<std::string, std::string> query;
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find('&', start);
        if (end == std::string::npos)
        {
            end = text.size();
        }
        const std::string pair = text.substr(start, end - start);
        const size_t      equals = pair.find('=');
        if (equals == std::string::npos)
        {
            query[pair] = "";
        }
        else
        {
            query[pair.substr(0, equals)] = pair.substr(equals + 1);
        }
        start = end + 1;
    }
    return query;
}

std::string quoted(const std::string& text)
{
    std::string out = "\"";
    for (const char c : text)
    {
        if (c == '"' || c == '\\')
        {
            out += '\\';
        }
        out += c;
    }
    return out + "\"";
}

bool flag(const std::map<std::string, std::string>& query, const char* name, bool& value)
{
    const auto it = query.find(name);
    if (it == query.end() || (it->second != "0" && it->second != "1"))
        return false;
    value = it->second == "1";
    return true;
}

} // namespace

ControlPort::ControlPort(const std::string& bind, uint16_t port, PcWorld& world,
                         std::function<void(const std::string&)> restart)
    : world_(world), restart_(std::move(restart)), listen_(new Socket)
{
    mbedtls_net_init(&listen_->net);
    const std::string portText = std::to_string(port);
    if (mbedtls_net_bind(&listen_->net, bind.c_str(), portText.c_str(), MBEDTLS_NET_PROTO_TCP) != 0)
    {
        delete listen_;
        throw std::runtime_error("the control port " + portText + " cannot be opened");
    }
    std::fprintf(stderr, "I control: http://%s:%u\n", bind.c_str(), static_cast<unsigned>(port));
    thread_ = std::thread([this] { serve(); });
}

// The process ends with the device: the thread is left to it.
ControlPort::~ControlPort()
{
    thread_.detach();
}

void ControlPort::serve()
{
    for (;;)
    {
        mbedtls_net_context client;
        mbedtls_net_init(&client);
        if (mbedtls_net_accept(&listen_->net, &client, nullptr, 0, nullptr) != 0)
        {
            mbedtls_net_free(&client);
            continue;
        }
        // The request line and the headers; a body is not read.
        std::string   request;
        unsigned char buffer[1024];
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 8192)
        {
            const int n = mbedtls_net_recv(&client, buffer, sizeof buffer);
            if (n <= 0)
                break;
            request.append(reinterpret_cast<char*>(buffer), static_cast<size_t>(n));
        }
        std::string  restartReason;
        Answer       answer{400, "{\"error\":\"bad request\"}"};
        const size_t space1 = request.find(' ');
        const size_t space2 = request.find(' ', space1 + 1);
        if (space1 != std::string::npos && space2 != std::string::npos)
        {
            const std::string method = request.substr(0, space1);
            const std::string target = request.substr(space1 + 1, space2 - space1 - 1);
            const size_t      mark = target.find('?');
            const std::string path = target.substr(0, mark);
            const auto query = mark == std::string::npos ? std::map<std::string, std::string>{}
                                                         : parseQuery(target.substr(mark + 1));
            answer = handle(method, path, query, restartReason);
        }
        const char* const status = answer.code == 200 ? "OK" : answer.code == 404 ? "Not Found" : "Bad Request";
        const std::string response = "HTTP/1.1 " + std::to_string(answer.code) + " " + status +
                                     "\r\nContent-Type: application/json\r\nContent-Length: " +
                                     std::to_string(answer.body.size()) + "\r\nConnection: close\r\n\r\n" + answer.body;
        size_t sent = 0;
        while (sent < response.size())
        {
            const int n = mbedtls_net_send(&client, reinterpret_cast<const unsigned char*>(response.data()) + sent,
                                           response.size() - sent);
            if (n <= 0)
                break;
            sent += static_cast<size_t>(n);
        }
        mbedtls_net_free(&client);
        if (!restartReason.empty())
        {
            // The new process opens the port again.
            mbedtls_net_free(&listen_->net);
            restart_(restartReason);
        }
    }
}

ControlPort::Answer ControlPort::handle(const std::string& method, const std::string& path,
                                        const std::map<std::string, std::string>& query, std::string& restartReason)
{
    const Answer ok{200, "{\"ok\":true}"};
    const Answer bad{400, "{\"error\":\"bad arguments\"}"};
    if (method == "GET" && path == "/state")
        return state();
    if (method != "POST")
        return Answer{404, "{\"error\":\"unknown request\"}"};
    bool on = false;
    if (path == "/motion")
    {
        if (!flag(query, "moving", on))
            return bad;
        world_.setMoving(on);
        return ok;
    }
    if (path == "/key")
    {
        // The search's health [K-130]: broken = the service cannot search.
        if (const auto search = query.find("search"); search != query.end())
        {
            if (search->second != "broken" && search->second != "ok")
                return bad;
            world_.setKeySearchBroken(search->second == "broken");
            return ok;
        }
        if (!flag(query, "present", on))
            return bad;
        if (!on)
        {
            world_.setKey(std::nullopt);
            return ok;
        }
        PcKey      key;
        const auto kind = query.find("kind");
        if (kind != query.end() && kind->second == "phone")
        {
            key.kind = KeyKind::Phone;
        }
        else if (kind != query.end() && kind->second != "token")
        {
            return bad;
        }
        const auto id = query.find("id");
        key.id = id == query.end() ? 1 : static_cast<KeyId>(std::strtoul(id->second.c_str(), nullptr, 10));
        world_.setKey(key);
        return ok;
    }
    if (path == "/loop")
    {
        const auto antenna = query.find("antenna");
        if (antenna == query.end() || (antenna->second != "a" && antenna->second != "b") || !flag(query, "cut", on))
            return bad;
        world_.setLoop(antenna->second == "a" ? Antenna::A : Antenna::B, on);
        return ok;
    }
    if (path == "/battery")
    {
        const auto level = query.find("level");
        if (level == query.end() || (level->second != "reserve" && level->second != "recovered"))
            return bad;
        world_.setBatteryReserve(level->second == "reserve");
        return ok;
    }
    if (path == "/external-power")
    {
        if (!flag(query, "on", on))
            return bad;
        world_.setExternalPower(on);
        return ok;
    }
    if (path == "/reset")
    {
        const auto reason = query.find("reason");
        const std::string text = reason == query.end() ? "software" : reason->second;
        if (text != "software" && text != "panic" && text != "watchdog" && text != "brownout")
            return bad;
        restartReason = text;
        return ok;
    }
    if (path == "/power-off")
    {
        restartReason = "power-off";
        return ok;
    }
    return Answer{404, "{\"error\":\"unknown request\"}"};
}

ControlPort::Answer ControlPort::state() const
{
    const PcStatus s = world_.status();
    std::string    body = "{\"life\":" + std::to_string(s.life) + ",\"asleep\":" + (s.asleep ? "true" : "false");
    if (s.asleep && s.wakeAtUs != 0)
    {
        const uint64_t now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                                       std::chrono::steady_clock::now().time_since_epoch())
                                                       .count());
        body += ",\"wake_in_s\":" + std::to_string(s.wakeAtUs > now ? (s.wakeAtUs - now) / 1'000'000 : 0);
    }
    body += ",\"state\":" + quoted(s.state) + ",\"movement\":" + quoted(s.movement) + ",\"power\":" + quoted(s.power) +
            ",\"last_event\":" + quoted(s.lastEvent) + ",\"outbox\":" + std::to_string(s.outbox) +
            ",\"boot_epoch\":" + std::to_string(s.bootEpoch) + ",\"last_exchange\":" + quoted(s.lastExchange) + "}";
    return Answer{200, body};
}

} // namespace ubisum::hostdevice
