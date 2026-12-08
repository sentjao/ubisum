#include "protocol/envelope/ProtectedHeader.h"
#include <qcbor/qcbor_decode.h>
#include <algorithm>

namespace ubisum::envelope {

namespace {

constexpr int64_t kLabelAlg = 1;
constexpr int64_t kLabelKid = 4;
constexpr int64_t kAlgEs256 = -7;

} // namespace

std::optional<Kid> ProtectedHeader::read(std::span<const uint8_t> encodedMap)
{
    QCBORDecodeContext decoder;
    QCBORDecode_Init(&decoder, UsefulBufC{encodedMap.data(), encodedMap.size()}, QCBOR_DECODE_MODE_NORMAL);

    QCBORItem map;
    if (QCBORDecode_GetNext(&decoder, &map) != QCBOR_SUCCESS || map.uDataType != QCBOR_TYPE_MAP)
        return std::nullopt;

    bool      hasAlg = false;
    bool      hasKid = false;
    Kid       kid    = {};
    QCBORItem entry;
    QCBORError error = QCBOR_SUCCESS;
    while ((error = QCBORDecode_GetNext(&decoder, &entry)) == QCBOR_SUCCESS)
    {
        // An item after the map, or a label that is not an integer.
        if (entry.uNestingLevel != 1 || entry.uLabelType != QCBOR_TYPE_INT64)
            return std::nullopt;
        switch (entry.label.int64) {
        case kLabelAlg:
            if (hasAlg || entry.uDataType != QCBOR_TYPE_INT64 || entry.val.int64 != kAlgEs256)
                return std::nullopt;
            hasAlg = true;
            break;
        case kLabelKid:
            if (hasKid || entry.uDataType != QCBOR_TYPE_BYTE_STRING || entry.val.string.len != kid.size())
                return std::nullopt;
            std::copy_n(static_cast<const uint8_t*>(entry.val.string.ptr), kid.size(), kid.begin());
            hasKid = true;
            break;
        default:
            return std::nullopt;
        }
    }
    if (error != QCBOR_ERR_NO_MORE_ITEMS || QCBORDecode_Finish(&decoder) != QCBOR_SUCCESS)
        return std::nullopt;
    if (!hasAlg || !hasKid)
        return std::nullopt;
    return kid;
}

} // namespace ubisum::envelope
