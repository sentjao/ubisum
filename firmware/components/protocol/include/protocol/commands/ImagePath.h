#pragma once
#include <string_view>

namespace ubisum::commands {

// OTA's image path, an allow-list over every byte: one or more segments, each
// a '/' followed by letters, digits, '.', '_' or '-', not beginning with a
// dot. So no "//" (by the URL rules another host), no empty or trailing
// segment, no "." or "..", no '\', '?', '#', '%', space or other byte. The
// device builds the address itself, its trust profile's host and this path:
// a command can never send it to another host.
class ImagePath {
public:
    static bool isValid(std::string_view path);
};

} // namespace ubisum::commands
