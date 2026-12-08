#include "core/session/SessionCounters.h"
#include "core/loop/Crc32.h"
#include <cstddef>
#include <limits>

namespace ubisum {

namespace {

constexpr const char* kTag = "session";

size_t crcLength() { return offsetof(SessionCounterData, crc); }

} // namespace

SessionCounters::SessionCounters(SessionCounterData& record, ILog& log) : record_(record), log_(log) {}

void SessionCounters::start()
{
    if (isValid())
    {
        log_.info(kTag, "failed exchanges in a row: %u", static_cast<unsigned>(record_.failedOnNetworkInARow));
        return;
    }
    log_.warn(kTag, "counter record not valid (a power loss or another layout): 0");
    record_ = SessionCounterData{};
    record_.magic = kSessionCounterMagic;
    seal();
}

void SessionCounters::signedAnswer()
{
    record_.failedOnNetworkInARow = 0;
    seal();
}

void SessionCounters::failure()
{
    if (record_.failedOnNetworkInARow < std::numeric_limits<uint32_t>::max())
    {
        ++record_.failedOnNetworkInARow;
    }
    seal();
}

bool SessionCounters::isValid() const
{
    return record_.magic == kSessionCounterMagic && record_.crc == crc32(&record_, crcLength());
}

void SessionCounters::seal() { record_.crc = crc32(&record_, crcLength()); }

} // namespace ubisum
