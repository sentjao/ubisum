#include <stdio.h>
#include "esp_attr.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "main.h"
#include "pmu.h"

const int AWAKE_MS = 5000;
const int SLEEP_S = 20;

static RTC_DATA_ATTR int boot_count = 0;

static void PrintWakeupCauses();
static void GoToSleep();

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(2000));

    uint8_t id = 0;
    if (pmu_init() && pmu_read_reg(0x03, &id)) {
        printf("PMU id = 0x%02X\n", id);

        printf("build: lesson2-uncomment_cpusldo\n");

        uint8_t reg80 = 0;
        if (pmu_read_reg(0x80, &reg80)) {
            printf("reg 0x80 = 0x%02X\n", reg80);
} else {
    printf("reg 0x80 read failed\n");
}
    } else {
        printf("PMU not responding\n");
    }

    pmu_power_down_unused();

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
