#include "TlsTransport.h"
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <algorithm>
#include <cstdio>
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
    mbedtls_ssl_conf_read_timeout(&tls.conf, timeoutS_ * 1000);
    if ((ret = mbedtls_ssl_setup(&tls.ssl, &tls.conf)) != 0)
        return fail("TLS setup: " + code(ret));
    if ((ret = mbedtls_ssl_set_hostname(&tls.ssl, host_.c_str())) != 0)
        return fail("SNI: " + code(ret));

    if ((ret = mbedtls_net_connect(&tls.net, host_.c_str(), port_.c_str(), MBEDTLS_NET_PROTO_TCP)) != 0)
        return fail("no connection to " + host_ + ":" + port_ + " (" + code(ret) + ")");
    mbedtls_ssl_set_bio(&tls.ssl, &tls.net, mbedtls_net_send, nullptr, mbedtls_net_recv_timeout);
    while ((ret = mbedtls_ssl_handshake(&tls.ssl)) != 0)
    {
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
            return fail("TLS handshake: " + code(ret) + ", verify flags 0x" +
                        std::to_string(mbedtls_ssl_get_verify_result(&tls.ssl)));
    }

    std::string out = "POST /batch HTTP/1.1\r\nHost: " + host_ + "\r\nContent-Type: " + kContentType +
                      "\r\nContent-Length: " + std::to_string(request.size()) + "\r\nConnection: close\r\n\r\n";
    out.append(reinterpret_cast<const char*>(request.data()), request.size());
    for (size_t sent = 0; sent < out.size();)
    {
        ret = mbedtls_ssl_write(&tls.ssl, reinterpret_cast<const unsigned char*>(out.data()) + sent, out.size() - sent);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (ret <= 0)
            return fail("TLS write: " + code(ret));
        sent += static_cast<size_t>(ret);
    }

    // The whole answer: a head and at most the modem's limit of body.
    std::string   in;
    const size_t  limit = kModemLimit + 1024;
    unsigned char chunk[2048];
    for (;;)
    {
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
