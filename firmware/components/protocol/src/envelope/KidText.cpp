#include "protocol/envelope/KidText.h"

namespace ubisum::envelope {

KidText::Text KidText::format(const Kid& kid)
{
    constexpr const char* kDigits = "0123456789abcdef";
    Text   text     = {};
    size_t position = 0;
    for (size_t i = 0; i < kid.size(); ++i)
    {
        // A dash before the 5th, 7th, 9th and 11th byte.
        if (i == 4 || i == 6 || i == 8 || i == 10)
        {
            text[position++] = '-';
        }
        text[position++] = kDigits[kid[i] >> 4];
        text[position++] = kDigits[kid[i] & 0x0F];
    }
    text[position] = '\0';
    return text;
}

} // namespace ubisum::envelope
