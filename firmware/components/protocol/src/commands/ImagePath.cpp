#include "protocol/commands/ImagePath.h"

namespace ubisum::commands {

namespace {

bool isPlain(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

} // namespace

bool ImagePath::isValid(std::string_view path)
{
    if (path.empty())
        return false;
    for (size_t i = 0; i < path.size(); ++i)
    {
        if (path[i] == '/')
        {
            // A segment starts: its first byte is there and is no dot.
            if (i + 1 == path.size() || !isPlain(path[i + 1]))
                return false;
            continue;
        }
        if (i == 0)
            return false;
        if (!isPlain(path[i]) && path[i] != '.')
            return false;
    }
    return true;
}

} // namespace ubisum::commands
