#pragma once
// The contract's samples, read from contracts/device/samples/protocol/v1/
// (the folder's path is compiled in by CMake): the vectors' binaries, the
// hex fields of their JSON, and the test keys.
#include <gtest/gtest.h>
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace ubisum::tests {

using Bytes = std::vector<uint8_t>;

// The parts one after another.
inline Bytes concat(std::initializer_list<Bytes> parts)
{
    Bytes all;
    for (const Bytes& part : parts)
    {
        all.insert(all.end(), part.begin(), part.end());
    }
    return all;
}

inline std::string samplePath(const std::string& relative)
{
    return std::string(UBISUM_PROTOCOL_SAMPLES_DIR) + "/" + relative;
}

inline Bytes readSampleBytes(const std::string& relative)
{
    std::ifstream file(samplePath(relative), std::ios::binary);
    EXPECT_TRUE(file.good()) << "missing sample " << relative;
    return Bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

inline std::string readSampleText(const std::string& relative)
{
    std::ifstream file(samplePath(relative));
    EXPECT_TRUE(file.good()) << "missing sample " << relative;
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

inline Bytes fromHex(const std::string& hex)
{
    Bytes bytes;
    for (size_t i = 0; i + 1 < hex.size(); i += 2)
    {
        bytes.push_back(static_cast<uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

// A string field of a vector's flat JSON object.
inline std::string jsonString(const std::string& json, const std::string& key)
{
    const std::regex field("\"" + key + "\"\\s*:\\s*\"([^\"]*)\"");
    std::smatch match;
    EXPECT_TRUE(std::regex_search(json, match, field)) << "no field " << key;
    return match.size() > 1 ? match[1].str() : std::string();
}

inline Bytes jsonHex(const std::string& json, const std::string& key)
{
    return fromHex(jsonString(json, key));
}

inline Bytes fromBase64(const std::string& text)
{
    static const std::string kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    Bytes    bytes;
    uint32_t bits  = 0;
    int      count = 0;
    for (const char c : text)
    {
        const size_t value = kAlphabet.find(c);
        if (value == std::string::npos)
            continue;
        bits = (bits << 6) | static_cast<uint32_t>(value);
        count += 6;
        if (count >= 8)
        {
            count -= 8;
            bytes.push_back(static_cast<uint8_t>(bits >> count));
        }
    }
    return bytes;
}

// The private scalar of a P-256 key in a PKCS #8 PEM file: the 32 bytes of
// ECPrivateKey's privateKey (INTEGER 1, then OCTET STRING of 32).
inline Bytes privateScalarFromPem(const std::string& relative)
{
    std::string pem = readSampleText(relative);
    pem = std::regex_replace(pem, std::regex("-----[^-]+-----"), "");
    const Bytes der = fromBase64(pem);
    static const Bytes kMarker = {0x02, 0x01, 0x01, 0x04, 0x20};
    const auto at = std::search(der.begin(), der.end(), kMarker.begin(), kMarker.end());
    EXPECT_NE(at, der.end()) << "no private key in " << relative;
    if (at == der.end() || der.end() - at < static_cast<ptrdiff_t>(kMarker.size() + 32))
        return {};
    return Bytes(at + static_cast<ptrdiff_t>(kMarker.size()), at + static_cast<ptrdiff_t>(kMarker.size() + 32));
}

// The public point of a P-256 key in a DER SubjectPublicKeyInfo file: its
// last 65 bytes, 04 x y.
inline Bytes publicPointFromDer(const std::string& relative)
{
    const Bytes der = readSampleBytes(relative);
    EXPECT_GE(der.size(), 65u);
    if (der.size() < 65)
        return {};
    return Bytes(der.end() - 65, der.end());
}

// A kid file's GUID text as its 16 bytes, read left to right.
inline Bytes kidFromText(std::string text)
{
    text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return !std::isxdigit(static_cast<unsigned char>(c)); }), text.end());
    return fromHex(text);
}

} // namespace ubisum::tests
