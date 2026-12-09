#include "HttpTransport.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
static void closeSocket(Socket s) { closesocket(s); }
#else
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using Socket = int;
constexpr Socket kNoSocket = -1;
static void closeSocket(Socket s) { close(s); }
#endif

namespace ubisum::pcdevice {

namespace {

constexpr const char* kContentType = "application/cose; cose-type=\"cose-sign1\"";

// Closes the connection on every way out.
struct Connection {
    Socket s = kNoSocket;
    ~Connection()
    {
        if (s != kNoSocket)
            closeSocket(s);
    }
};

bool sendAll(Socket s, const char* data, size_t length)
{
    while (length > 0)
    {
        const int sent = send(s, data, static_cast<int>(std::min<size_t>(length, 1 << 20)), 0);
        if (sent <= 0)
            return false;
        data += sent;
        length -= static_cast<size_t>(sent);
    }
    return true;
}

void setTimeout(Socket s, uint32_t seconds)
{
#ifdef _WIN32
    const DWORD ms = seconds * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{static_cast<time_t>(seconds), 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

} // namespace

HttpTransport::HttpTransport(std::string host, uint16_t port, uint32_t timeoutS)
    : host_(std::move(host)), port_(port), timeoutS_(timeoutS)
{
#ifdef _WIN32
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
#endif
}

HttpTransport::~HttpTransport()
{
#ifdef _WIN32
    WSACleanup();
#endif
}

std::optional<size_t> HttpTransport::fail(const std::string& why)
{
    lastError_ = why;
    return std::nullopt;
}

std::optional<size_t> HttpTransport::exchange(OpToken, std::span<const uint8_t> request, std::span<uint8_t> reply)
{
    addrinfo  hints{};
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found   = nullptr;
    if (getaddrinfo(host_.c_str(), std::to_string(port_).c_str(), &hints, &found) != 0 || !found)
        return fail("no address for " + host_);
    Connection c;
    for (addrinfo* a = found; a && c.s == kNoSocket; a = a->ai_next)
    {
        c.s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (c.s == kNoSocket)
            continue;
        setTimeout(c.s, timeoutS_);
        if (connect(c.s, a->ai_addr, static_cast<int>(a->ai_addrlen)) != 0)
        {
            closeSocket(c.s);
            c.s = kNoSocket;
        }
    }
    freeaddrinfo(found);
    if (c.s == kNoSocket)
        return fail("no connection to " + host_ + ":" + std::to_string(port_));

    const std::string head = "POST /batch HTTP/1.1\r\nHost: " + host_ + "\r\nContent-Type: " + kContentType +
                             "\r\nContent-Length: " + std::to_string(request.size()) + "\r\nConnection: close\r\n\r\n";
    if (!sendAll(c.s, head.data(), head.size()) ||
        !sendAll(c.s, reinterpret_cast<const char*>(request.data()), request.size()))
        return fail("the request was not sent");

    // The whole answer, up to the reply buffer plus a head.
    std::vector<char> in;
    const size_t      limit = reply.size() + 4096;
    char              chunk[4096];
    for (;;)
    {
        const int got = recv(c.s, chunk, sizeof chunk, 0);
        if (got < 0)
            return fail("the reply timed out or broke");
        if (got == 0)
            break;
        in.insert(in.end(), chunk, chunk + got);
        if (in.size() > limit)
            return fail("the reply is larger than the buffer");
    }
    const std::string text(in.begin(), in.end());
    const size_t      end = text.find("\r\n\r\n");
    if (end == std::string::npos)
        return fail("no HTTP head");
    if (text.compare(0, 12, "HTTP/1.1 200") != 0 && text.compare(0, 12, "HTTP/1.0 200") != 0)
        return fail("not HTTP 200: " + text.substr(0, text.find("\r\n")));
    const size_t bodyLength = in.size() - (end + 4);
    if (bodyLength > reply.size())
        return fail("the reply is larger than the buffer");
    std::copy(in.begin() + static_cast<std::ptrdiff_t>(end + 4), in.end(), reply.begin());
    lastError_.clear();
    return bodyLength;
}

} // namespace ubisum::pcdevice
