#pragma once
#include <cstddef>
#include <cstring>

namespace ubisum::batch {

// A text into a nanopb string field (its bound + 1 for the terminating zero).
class TextField {
public:
    TextField() = delete;

    // Copies and answers true; an empty or missing text, or one longer than
    // the field's bound, is not written and answers false: the field is left
    // unset, never cut.
    template <size_t N>
    static bool copy(const char* text, char (&field)[N])
    {
        if (text == nullptr)
            return false;
        const size_t length = std::strlen(text);
        if (length == 0 || length >= N)
            return false;
        std::memcpy(field, text, length + 1);
        return true;
    }
};

} // namespace ubisum::batch
