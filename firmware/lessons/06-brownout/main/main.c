// Lesson 6: does a variable in RTC_NOINIT_ATTR memory survive a brownout reset?
// And does the RTC timer, the core's monotonic clock, keep counting through it?
//
// Every start writes one line into a short history kept in NVS: the reset
// reason, whether the RTC_NOINIT probe still held its value, and the RTC
// timer at the start. The history
// is printed every 10 seconds, so it can be read over USB after the test, when
// the board runs from USB again. No UART adapter is needed.

#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_rtc_time.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define BUILD_LABEL "lesson6-brownout-2"

#define PROBE_MAGIC 0x55425236u   // "UBR6"
#define HISTORY_SIZE 32

// Lives in RTC memory that no reset initializes. A power loss leaves garbage,
// which the magic and the check word tell from a kept value.
typedef struct
{
    uint32_t magic;
    uint32_t starts;   // Starts this value has lived through.
    uint32_t check;    // ~(magic ^ starts)
} Probe;

typedef struct
{
    uint64_t rtcUs;         // The RTC timer at this start: the core's monotonic clock.
    uint32_t start;         // Start number from NVS: survives everything.
    uint32_t probeStarts;   // The probe's count after this start; 1 means it was lost.
    uint8_t  reason;        // esp_reset_reason_t
    uint8_t  probeKept;
    uint8_t  rtcDataKept;
    uint8_t  unused;
} HistoryEntry;

typedef struct
{
    uint32_t     count;   // Entries written so far; the newest is at (count - 1) % HISTORY_SIZE.
    HistoryEntry entries[HISTORY_SIZE];
} History;

static RTC_NOINIT_ATTR Probe probe;
// Set to 0 at every start but a deep-sleep wake: the control.
static RTC_DATA_ATTR uint32_t rtcDataStarts = 0;

static History history;
static bool historySaved;

static const char* ReasonName(int reason)
{
    switch (reason)
    {
        case ESP_RST_UNKNOWN:    return "UNKNOWN";
        case ESP_RST_POWERON:    return "POWERON";
        case ESP_RST_EXT:        return "EXT";
        case ESP_RST_SW:         return "SW";
        case ESP_RST_PANIC:      return "PANIC";
        case ESP_RST_INT_WDT:    return "INT_WDT";
        case ESP_RST_TASK_WDT:   return "TASK_WDT";
        case ESP_RST_WDT:        return "WDT";
        case ESP_RST_DEEPSLEEP:  return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:   return "BROWNOUT";
        case ESP_RST_SDIO:       return "SDIO";
        case ESP_RST_USB:        return "USB";
        case ESP_RST_JTAG:       return "JTAG";
        case ESP_RST_EFUSE:      return "EFUSE";
        case ESP_RST_PWR_GLITCH: return "PWR_GLITCH";
        case ESP_RST_CPU_LOCKUP: return "CPU_LOCKUP";
        default:                 return "OTHER";
    }
}

static bool IsProbeKept(void)
{
    return probe.magic == PROBE_MAGIC && probe.check == ~(PROBE_MAGIC ^ probe.starts);
}

static void AdvanceProbe(bool kept)
{
    if (kept)
    {
        probe.starts++;
    }
    else
    {
        probe.magic = PROBE_MAGIC;
        probe.starts = 1;
    }
    probe.check = ~(PROBE_MAGIC ^ probe.starts);
}

// Reads the history, appends this start and writes it back. False: NVS failed;
// the history in RAM then holds this start alone.
static bool SaveStart(esp_reset_reason_t reason, bool probeKept, bool rtcDataKept, uint64_t rtcUs)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    nvs_handle_t handle = 0;
    if (err == ESP_OK)
    {
        err = nvs_open("lesson6", NVS_READWRITE, &handle);
    }
    memset(&history, 0, sizeof history);
    if (err == ESP_OK)
    {
        size_t size = sizeof history;
        const esp_err_t read = nvs_get_blob(handle, "history", &history, &size);
        if (read != ESP_OK || size != sizeof history)
        {
            memset(&history, 0, sizeof history);
        }
    }

    HistoryEntry* entry = &history.entries[history.count % HISTORY_SIZE];
    entry->rtcUs = rtcUs;
    entry->start = history.count + 1;
    entry->probeStarts = probe.starts;
    entry->reason = (uint8_t)reason;
    entry->probeKept = probeKept ? 1 : 0;
    entry->rtcDataKept = rtcDataKept ? 1 : 0;
    entry->unused = 0;
    history.count++;

    if (err == ESP_OK)
    {
        err = nvs_set_blob(handle, "history", &history, sizeof history);
    }
    if (err == ESP_OK)
    {
        err = nvs_commit(handle);
    }
    if (handle != 0)
    {
        nvs_close(handle);
    }
    return err == ESP_OK;
}

static void PrintHistory(void)
{
    const int64_t uptimeMs = esp_timer_get_time() / 1000;
    printf("\n=== %s, up %" PRId64 ".%03d s", BUILD_LABEL, uptimeMs / 1000, (int)(uptimeMs % 1000));
#ifdef CONFIG_ESP_BROWNOUT_DET_LVL
    printf(", brownout level %d", CONFIG_ESP_BROWNOUT_DET_LVL);
#endif
    printf("%s ===\n", historySaved ? "" : ", HISTORY NOT SAVED (NVS error)");
    printf("start  reason       RTC_NOINIT probe     RTC_DATA  RTC timer at start\n");
    const uint32_t shown = history.count < HISTORY_SIZE ? history.count : HISTORY_SIZE;
    for (uint32_t i = history.count - shown; i < history.count; ++i)
    {
        const HistoryEntry* e = &history.entries[i % HISTORY_SIZE];
        char probeText[24];
        if (e->probeKept)
        {
            snprintf(probeText, sizeof probeText, "kept (%" PRIu32 ")", e->probeStarts);
        }
        else
        {
            snprintf(probeText, sizeof probeText, "LOST");
        }
        printf("%5" PRIu32 "  %-11s  %-19s  %-8s  %" PRIu64 ".%03u s\n", e->start, ReasonName(e->reason),
               probeText, e->rtcDataKept ? "kept" : "reset", e->rtcUs / 1000000,
               (unsigned)(e->rtcUs / 1000 % 1000));
    }
    fflush(stdout);
}

void app_main(void)
{
    const uint64_t rtcUs = esp_rtc_get_time_us();
    const esp_reset_reason_t reason = esp_reset_reason();
    const bool probeKept = IsProbeKept();
    AdvanceProbe(probeKept);
    const bool rtcDataKept = rtcDataStarts != 0;
    rtcDataStarts++;

    // Saved at once, before anything waits: a start that is cut short by the
    // next dip is still in the history.
    historySaved = SaveStart(reason, probeKept, rtcDataKept, rtcUs);

    // The USB console needs a moment after a start; nothing above waits for it.
    vTaskDelay(pdMS_TO_TICKS(3000));
    for (;;)
    {
        PrintHistory();
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
