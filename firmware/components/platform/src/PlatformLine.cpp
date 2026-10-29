#include "platform/PlatformLine.h"
#include "esp_ota_ops.h"
#include "soc/rtc.h"

namespace ubisum {

namespace {

const char* slowClockName(soc_rtc_slow_clk_src_t src)
{
    switch (src) {
        case SOC_RTC_SLOW_CLK_SRC_RC_SLOW:
            return "internal RC";
        case SOC_RTC_SLOW_CLK_SRC_XTAL32K:
            return "32 kHz crystal";
        case SOC_RTC_SLOW_CLK_SRC_RC_FAST_D256:
            return "internal 8 MHz / 256";
        case SOC_RTC_SLOW_CLK_SRC_INVALID:
            return "invalid";
    }
    return "?";
}

} // namespace

void logPlatformLine(ILog& log, esp_err_t nvsStatus)
{
    const esp_partition_t* running = esp_ota_get_running_partition();
    log.info("start", "platform: slow clock %s, partition %s, NVS %s", slowClockName(rtc_clk_slow_src_get()),
             running != nullptr ? running->label : "?", esp_err_to_name(nvsStatus));
}

} // namespace ubisum
