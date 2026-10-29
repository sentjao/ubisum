#include "platform/WaitTicksMapper.h"

namespace ubisum {

uint32_t WaitTicksMapper::ticks(uint64_t nowUs, std::optional<uint64_t> atUs, uint32_t tickUs, uint32_t forever)
{
    if (!atUs)
        return forever;
    if (*atUs <= nowUs)
        return 1;
    const uint64_t d = *atUs - nowUs;
    uint64_t t = d / tickUs;
    if (d % tickUs != 0)
    {
        ++t;
    }
    const uint64_t longest = static_cast<uint64_t>(forever) - 1;
    if (t > longest)
        return static_cast<uint32_t>(longest);
    return static_cast<uint32_t>(t);
}

} // namespace ubisum
