#include <stdio.h>
#include "esp_attr.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "main.h"

const int AWAKE_MS = 5000;
const int SLEEP_S = 20;

static RTC_DATA_ATTR int boot_count = 0;

static void PrintWakeupCauses();
static void GoToSleep();

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(2000));

    PrintWakeupCauses();

    vTaskDelay(pdMS_TO_TICKS(AWAKE_MS));

    GoToSleep();
}

void PrintWakeupCauses()
{
    boot_count++;
    uint32_t causes = esp_sleep_get_wakeup_causes();
    printf("\n=== boot #%d, wake cause %d ===\n", boot_count, (int)causes);
    if (causes & BIT(ESP_SLEEP_WAKEUP_TIMER))
    {
        printf("woke by timer\n");
    }
    fflush(stdout);
}

void GoToSleep()
{
    printf("Sleeping for %d seconds...\n", SLEEP_S);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_S * 1000000ULL);
    esp_deep_sleep_start();
}
