#include "protocol/envelope/EnvelopeReader.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/envelope/ISigner.h"
#include "protocol/envelope/ProtectedHeader.h"
#include <qcbor/qcbor_decode.h>
#include <t_cose/t_cose_sign1_verify.h>

namespace ubisum::envelope {

namespace {

// What the checks after the shape need: read, not yet trusted.
struct Elements {
    UsefulBufC protectedBytes;
    UsefulBufC signature;
};

bool isCoseSign1Array(QCBORDecodeContext& decoder, const QCBORItem& item)
{
    if (item.uDataType != QCBOR_TYPE_ARRAY || item.val.uCount != 4)
        return false;
    // Tag 18 and no other.
    return QCBORDecode_GetNthTag(&decoder, &item, 0) == CBOR_TAG_COSE_SIGN1
        && QCBORDecode_GetNthTag(&decoder, &item, 1) == CBOR_TAG_INVALID64;
}

bool nextOfType(QCBORDecodeContext& decoder, QCBORItem& item, uint8_t type)
{
    return QCBORDecode_GetNext(&decoder, &item) == QCBOR_SUCCESS && item.uNestingLevel == 1 && item.uDataType == type;
}

// The shape before the signature: tag, array, element types, headers,
// nothing after. The order of the checks follows the reply's verdict table.
std::expected<Elements, EnvelopeFault> readShape(std::span<const uint8_t> message)
{
    QCBORDecodeContext decoder;
    QCBORDecode_Init(&decoder, UsefulBufC{message.data(), message.size()}, QCBOR_DECODE_MODE_NORMAL);

    QCBORItem item;
    if (QCBORDecode_GetNext(&decoder, &item) != QCBOR_SUCCESS || !isCoseSign1Array(decoder, item))
        return std::unexpected(EnvelopeFault::Malformed);

    Elements elements;
    if (!nextOfType(decoder, item, QCBOR_TYPE_BYTE_STRING))
        return std::unexpected(EnvelopeFault::Malformed);
    elements.protectedBytes = item.val.string;

    // A map's entries would come next: a non-empty one is refused here.
    if (!nextOfType(decoder, item, QCBOR_TYPE_MAP))
        return std::unexpected(EnvelopeFault::Malformed);
    if (item.val.uCount != 0)
        return std::unexpected(EnvelopeFault::UnprotectedHeader);

    // The payload embedded: a detached one (nil) is refused.
    if (!nextOfType(decoder, item, QCBOR_TYPE_BYTE_STRING))
        return std::unexpected(EnvelopeFault::Malformed);

    if (!nextOfType(decoder, item, QCBOR_TYPE_BYTE_STRING))
        return std::unexpected(EnvelopeFault::Malformed);
    elements.signature = item.val.string;

    const QCBORError end = QCBORDecode_Finish(&decoder);
    if (end == QCBOR_ERR_EXTRA_BYTES)
        return std::unexpected(EnvelopeFault::TrailingBytes);
    if (end != QCBOR_SUCCESS)
        return std::unexpected(EnvelopeFault::Malformed);
    return elements;
}

} // namespace

EnvelopeReader::EnvelopeReader(const ICloudKeyStore& keys)
    : keys_(keys)
{
}

std::expected<std::span<const uint8_t>, EnvelopeFault> EnvelopeReader::read(std::span<const uint8_t> message) const
{
    if (message.size() > constants::kReplyLimit)
        return std::unexpected(EnvelopeFault::TooLarge);

    const std::expected<Elements, EnvelopeFault> elements = readShape(message);
    if (!elements)
        return std::unexpected(elements.error());

    const std::optional<Kid> kid = ProtectedHeader::read(
        std::span<const uint8_t>(static_cast<const uint8_t*>(elements->protectedBytes.ptr), elements->protectedBytes.len));
    if (!kid)
        return std::unexpected(EnvelopeFault::ProtectedHeader);

    const std::optional<psa_key_id_t> key = keys_.find(*kid);
    if (!key)
        return std::unexpected(EnvelopeFault::UnknownKid);

    if (elements->signature.len != sizeof(EcdsaSignature))
        return std::unexpected(EnvelopeFault::BadSignature);

    struct t_cose_key verificationKey = T_COSE_NULL_KEY;
    verificationKey.crypto_lib   = T_COSE_CRYPTO_LIB_PSA;
    verificationKey.k.key_handle = *key;

    struct t_cose_sign1_verify_ctx verifier;
    t_cose_sign1_verify_init(&verifier, T_COSE_OPT_TAG_REQUIRED);
    t_cose_sign1_set_verification_key(&verifier, verificationKey);
    struct q_useful_buf_c payload = NULL_Q_USEFUL_BUF_C;
    if (t_cose_sign1_verify(&verifier, q_useful_buf_c{message.data(), message.size()}, &payload, nullptr) != T_COSE_SUCCESS)
        return std::unexpected(EnvelopeFault::BadSignature);

    return std::span<const uint8_t>(static_cast<const uint8_t*>(payload.ptr), payload.len);
}

} // namespace ubisum::envelope
