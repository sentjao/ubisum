#include "platform/EspGateSync.h"
#include "platform/WaitTicksMapper.h"

namespace ubisum {

EspGateSync::EspGateSync() : group_(xEventGroupCreateStatic(&storage_))
{
}

void EspGateSync::waitOpenSignal(uint64_t timeoutUs)
{
    const uint32_t ticks = WaitTicksMapper::ticks(0, timeoutUs, portTICK_PERIOD_MS * 1000u, portMAX_DELAY);
    xEventGroupWaitBits(group_, kOpen, pdFALSE, pdTRUE, ticks);
}

void EspGateSync::signalOpen()
{
    xEventGroupSetBits(group_, kOpen);
}

void EspGateSync::clearOpenSignal()
{
    xEventGroupClearBits(group_, kOpen);
}

} // namespace ubisum
