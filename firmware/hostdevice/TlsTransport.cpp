#include "TlsTransport.h"
#if defined(_WIN32)
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include "protocol/session/Session.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace ubisum::hostdevice {

namespace {

constexpr const char* kContentType = "application/cose; cose-type=\"cose-sign1\"";

const int      kCipherSuites[] = {MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, 0};
const uint16_t kGroups[]       = {MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_NONE};

std::string code(int ret)
{
    char text[16];
    std::snprintf(text, sizeof text, "-0x%04x", static_cast<unsigned>(-ret));
    return text;
}

// One connection's state, freed on every way out.
struct Tls {
    mbedtls_net_context net;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config  conf;
    mbedtls_x509_crt    root;
    Tls()
    {
        mbedtls_net_init(&net);
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&conf);
        mbedtls_x509_crt_init(&root);
    }
    ~Tls()
    {
        mbedtls_ssl_close_notify(&ssl);
        mbedtls_net_free(&net);
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_x509_crt_free(&root);
    }
};

// The time left until `end`, in milliseconds for Mbed TLS's read timeout; at
// least 1, since 0 there means "wait for ever".
uint32_t millisecondsLeft(std::chrono::steady_clock::time_point end)
{
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now());
    return left.count() <= 0 ? 1 : static_cast<uint32_t>(left.count());
}

#if defined(_WIN32)
using Socket                    = SOCKET;
constexpr Socket kNoSocket      = INVALID_SOCKET;
void             closeSocket(Socket s) { closesocket(s); }
bool             setBlocking(Socket s, bool blocking)
{
    u_long nonBlocking = blocking ? 0 : 1;
    return ioctlsocket(s, FIONBIO, &nonBlocking) == 0;
}
bool connectPending() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
using Socket                    = int;
constexpr Socket kNoSocket      = -1;
void             closeSocket(Socket s) { close(s); }
bool             setBlocking(Socket s, bool blocking)
{
    const int flags = fcntl(s, F_GETFL, 0);
    return flags >= 0 && fcntl(s, F_SETFL, blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK) == 0;
}
bool connectPending() { return errno == EINPROGRESS; }
#endif

// A TCP connection made by `end`, the socket blocking again, its sends
// bounded by the time left; none when the time runs out first. The name's
// lookup is not bounded: the host device's server is local or in the
// container's own network.
std::optional<Socket> connectBy(const std::string& host, const std::string& port, std::chrono::steady_clock::time_point end)
{
#if defined(_WIN32)
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return std::nullopt;
#endif
    addrinfo hints{};
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* found   = nullptr;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &found) != 0)
        return std::nullopt;
    std::optional<Socket> connected;
    for (addrinfo* at = found; at != nullptr && !connected; at = at->ai_next)
    {
        const Socket s = socket(at->ai_family, at->ai_socktype, at->ai_protocol);
        if (s == kNoSocket)
            continue;
        if (setBlocking(s, false) && (connect(s, at->ai_addr, static_cast<int>(at->ai_addrlen)) == 0 || connectPending()))
        {
            const uint32_t ms = millisecondsLeft(end);
            timeval        wait{static_cast<long>(ms / 1000), static_cast<long>((ms % 1000) * 1000)};
            // Windows tells a refused connection in the exception set, never
            // in the writable one.
            fd_set writable;
            fd_set failed;
            FD_ZERO(&writable);
            FD_ZERO(&failed);
            FD_SET(s, &writable);
            FD_SET(s, &failed);
            int       error  = 0;
            socklen_t length = sizeof error;
            if (select(static_cast<int>(s) + 1, nullptr, &writable, &failed, &wait) > 0 && FD_ISSET(s, &writable) &&
                getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) == 0 && error == 0 &&
                setBlocking(s, true))
            {
#if defined(_WIN32)
                const DWORD sendWait = ms;
#else
                const timeval sendWait = wait;
#endif
                setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&sendWait), sizeof sendWait);
                connected = s;
                continue;
            }
        }
        closeSocket(s);
    }
    freeaddrinfo(found);
    return connected;
}

// The body's length the head announces, if it does.
std::optional<size_t> contentLength(const std::string& head)
{
    std::string lower = head;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const size_t at = lower.find("\r\ncontent-length:");
    if (at == std::string::npos)
        return std::nullopt;
    return static_cast<size_t>(std::strtoul(head.c_str() + at + 17, nullptr, 10));
}

} // namespace

TlsTransport::TlsTransport(std::string host, uint16_t port, std::vector<uint8_t> rootDer, uint32_t timeoutS)
    : host_(std::move(host)), port_(std::to_string(port)), rootDer_(std::move(rootDer)), timeoutS_(timeoutS)
{
}

std::optional<size_t> TlsTransport::fail(std::string why)
{
    lastError_ = std::move(why);
    return std::nullopt;
}

std::optional<size_t> TlsTransport::exchange(OpToken, std::span<const uint8_t> request, std::span<uint8_t> reply)
{
    if (request.size() > kModemLimit)
        return fail("the request is over the modem's limit");
    // One deadline for the whole exchange - the handshake, the send and the
    // reply - as the session counts it in its worst case.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(session::Session::kExchangeWorstUs);
    const auto expired = [&] { return std::chrono::steady_clock::now() >= deadline; };

    Tls tls;
    int ret = mbedtls_x509_crt_parse_der(&tls.root, rootDer_.data(), rootDer_.size());
    if (ret != 0)
        return fail("the root does not parse: " + code(ret));
    ret = mbedtls_ssl_config_defaults(&tls.conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0)
        return fail("TLS defaults: " + code(ret));
    mbedtls_ssl_conf_min_tls_version(&tls.conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&tls.conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_ciphersuites(&tls.conf, kCipherSuites);
    mbedtls_ssl_conf_groups(&tls.conf, kGroups);
    mbedtls_ssl_conf_authmode(&tls.conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&tls.conf, &tls.root, nullptr);
    mbedtls_ssl_conf_read_timeout(&tls.conf, std::min(timeoutS_ * 1000, millisecondsLeft(deadline)));
    if ((ret = mbedtls_ssl_setup(&tls.ssl, &tls.conf)) != 0)
        return fail("TLS setup: " + code(ret));
    if ((ret = mbedtls_ssl_set_hostname(&tls.ssl, host_.c_str())) != 0)
        return fail("SNI: " + code(ret));

    const std::optional<Socket> connection = connectBy(host_, port_, deadline);
    if (!connection)
        return fail("no connection to " + host_ + ":" + port_ + " in the exchange's time");
    tls.net.fd = static_cast<int>(*connection);
    mbedtls_ssl_set_bio(&tls.ssl, &tls.net, mbedtls_net_send, nullptr, mbedtls_net_recv_timeout);
    while ((ret = mbedtls_ssl_handshake(&tls.ssl)) != 0)
    {
        if (expired())
            return fail("the exchange's time ran out in the handshake");
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
            return fail("TLS handshake: " + code(ret) + ", verify flags 0x" +
                        std::to_string(mbedtls_ssl_get_verify_result(&tls.ssl)));
    }

    std::string out = "POST /batch HTTP/1.1\r\nHost: " + host_ + "\r\nContent-Type: " + kContentType +
                      "\r\nContent-Length: " + std::to_string(request.size()) + "\r\nConnection: close\r\n\r\n";
    out.append(reinterpret_cast<const char*>(request.data()), request.size());
    for (size_t sent = 0; sent < out.size();)
    {
        if (expired())
            return fail("the exchange's time ran out in the send");
        ret = mbedtls_ssl_write(&tls.ssl, reinterpret_cast<const unsigned char*>(out.data()) + sent, out.size() - sent);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (ret <= 0)
            return fail("TLS write: " + code(ret));
        sent += static_cast<size_t>(ret);
    }

    // The whole answer: a head and at most the modem's limit of body; complete
    // at its Content-Length, or at the close when the head names none.
    std::string   in;
    const size_t  limit = kModemLimit + 1024;
    unsigned char chunk[2048];
    for (;;)
    {
        if (const size_t headEnd = in.find("\r\n\r\n"); headEnd != std::string::npos)
        {
            const std::optional<size_t> length = contentLength(in.substr(0, headEnd + 2));
            if (length && in.size() - (headEnd + 4) >= *length)
            {
                in.resize(headEnd + 4 + *length);
                break;
            }
        }
        if (expired())
            return fail("the reply timed out");
        mbedtls_ssl_conf_read_timeout(&tls.conf, std::min(timeoutS_ * 1000, millisecondsLeft(deadline)));
        ret = mbedtls_ssl_read(&tls.ssl, chunk, sizeof chunk);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (ret == 0 || ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
            break;
        if (ret < 0)
            return fail(ret == MBEDTLS_ERR_SSL_TIMEOUT ? std::string("the reply timed out") : "TLS read: " + code(ret));
        in.append(reinterpret_cast<const char*>(chunk), static_cast<size_t>(ret));
        if (in.size() > limit)
            return fail("the reply is over the modem's limit");
    }
    const size_t end = in.find("\r\n\r\n");
    if (end == std::string::npos)
        return fail("no HTTP head");
    if (in.compare(0, 12, "HTTP/1.1 200") != 0 && in.compare(0, 12, "HTTP/1.0 200") != 0)
        return fail("not HTTP 200: " + in.substr(0, in.find("\r\n")));
    const size_t bodyLength = in.size() - (end + 4);
    if (bodyLength > kModemLimit || bodyLength > reply.size())
        return fail("the reply is over the modem's limit");
    std::copy(in.begin() + static_cast<std::ptrdiff_t>(end + 4), in.end(), reply.begin());
    lastError_.clear();
    return bodyLength;
}

} // namespace ubisum::hostdevice
