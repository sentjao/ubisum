#include "HostKeys.h"
#include <mbedtls/pk.h>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace ubisum::hostdevice {

namespace {

std::vector<unsigned char> readFile(const std::string& path, bool text)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot read " + path);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text)
        bytes.push_back(0);   // PEM is parsed as a C string, its NUL counted.
    return bytes;
}

// A parsed key into PSA with exactly this policy.
psa_key_id_t import(const mbedtls_pk_context& pk, psa_key_type_t type, psa_key_usage_t usage, const std::string& what)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, type);
    psa_set_key_bits(&attributes, 256);
    psa_set_key_usage_flags(&attributes, usage);
    psa_set_key_algorithm(&attributes, usage == PSA_KEY_USAGE_SIGN_HASH ? PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256)
                                                                         : PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    mbedtls_svc_key_id_t id = 0;
    if (mbedtls_pk_import_into_psa(&pk, &attributes, &id) != 0)
        throw std::runtime_error("cannot import " + what);
    return id;
}

} // namespace

HostKey HostKey::devicePrivate(const std::string& pemPath)
{
    const std::vector<unsigned char> pem = readFile(pemPath, true);
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    if (mbedtls_pk_parse_key(&pk, pem.data(), pem.size(), nullptr, 0) != 0)
    {
        mbedtls_pk_free(&pk);
        throw std::runtime_error("cannot parse " + pemPath);
    }
    const psa_key_id_t id = import(pk, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1), PSA_KEY_USAGE_SIGN_HASH, pemPath);
    mbedtls_pk_free(&pk);
    return HostKey(id);
}

HostKey HostKey::cloudPublic(const std::string& derPath)
{
    const std::vector<unsigned char> der = readFile(derPath, false);
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    if (mbedtls_pk_parse_public_key(&pk, der.data(), der.size()) != 0)
    {
        mbedtls_pk_free(&pk);
        throw std::runtime_error("cannot parse " + derPath);
    }
    const psa_key_id_t id = import(pk, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1), PSA_KEY_USAGE_VERIFY_HASH, derPath);
    mbedtls_pk_free(&pk);
    return HostKey(id);
}

HostKey::~HostKey()
{
    if (id_ != 0)
        psa_destroy_key(id_);
}

envelope::Kid kidFromFile(const std::string& path)
{
    const std::vector<unsigned char> text = readFile(path, false);
    envelope::Kid kid{};
    size_t        n = 0;
    int           high = -1;
    for (const unsigned char c : text)
    {
        int digit = -1;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        if (digit < 0)
            continue;
        if (high < 0)
        {
            high = digit;
            continue;
        }
        if (n == kid.size())
            throw std::runtime_error(path + ": more than 16 bytes");
        kid[n++] = static_cast<uint8_t>((high << 4) | digit);
        high = -1;
    }
    if (n != kid.size())
        throw std::runtime_error(path + ": not 16 bytes");
    return kid;
}

} // namespace ubisum::hostdevice
