#include <stdio.h>
#include "esp_attr.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "main.h"
#include "pmu.h"

#include <string.h>
#include "driver/uart.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pmu.h"

static const uart_port_t MODEM_UART_PORT   = UART_NUM_1;
static const gpio_num_t  MODEM_TX_GPIO     = GPIO_NUM_5;
static const gpio_num_t  MODEM_RX_GPIO     = GPIO_NUM_4;
static const gpio_num_t  MODEM_PWRKEY_GPIO = GPIO_NUM_41;
static const int         MODEM_BAUD        = 115200;

#define MODEM_BUF_SIZE    1024
#define MODEM_RESP_SIZE   256

static void modem_pwrkey_pulse(void);
static bool modem_send_at(const char *cmd, char *resp, size_t resp_size, int timeout_ms);
static void modem_uart_init(void);
static bool modem_cmd(const char *cmd, char *resp, size_t size, int timeout_ms);

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(2000));

    printf("build: lesson3-modem-hello\n");

    uint8_t id = 0;
    uint8_t reg80 = 0;

    if (pmu_init() && pmu_read_reg(0x03, &id)) {
        printf("PMU id = 0x%02X\n", id);
        if (pmu_read_reg(0x80, &reg80)) {
            printf("reg 0x80 = 0x%02X\n", reg80);
        } else {
            printf("reg 0x80 read failed\n");
        }
    } else {
        printf("PMU not responding\n");
    }

    pmu_power_down_unused();
    bool was_powered = (reg80 & 0x04) != 0;

        
    pmu_modem_power(true);
    vTaskDelay(pdMS_TO_TICKS(500));      // дать питанию установиться

    modem_uart_init();

    if (!was_powered) {
        modem_pwrkey_pulse();      // питания не было — модуль точно выключен
    }
    
    char resp[256];
    bool alive = false;
    for (int i = 0; i < 30; i++) {
        if (modem_cmd("AT", resp, sizeof(resp), 1000)) {
            alive = true;
            break;
        }
        if (i % 8 == 7) {
            printf("pulsing PWRKEY\n");
            modem_pwrkey_pulse();  // молчит слишком долго — пробуем разбудить
        }
    }

    if (!alive) {
        printf("modem did not answer\n");
    }
    else {
        printf("modem is up\n");

        modem_cmd("ATE0", resp, sizeof(resp), 1000);
        modem_cmd("AT+CNETLIGHT=0", resp, sizeof(resp),1000);

        if (modem_cmd("AT+SIMCOMATI", resp, sizeof(resp), 3000)) {
            printf("--- modem info ---\n%s------------------\n", resp);
        }

        printf("powering modem off\n");

        if (modem_cmd("AT+CPOWD=1", resp, sizeof(resp), 10000)) {
            printf("poweroff resp: [%s]\n", resp);
        }

        vTaskDelay(pdMS_TO_TICKS(10000));
    }

    pmu_modem_power(false);
    printf("modem rail off\n");

    esp_sleep_enable_timer_wakeup(30ULL * 1000000);
    printf("sleeping\n");
    esp_deep_sleep_start();
}

static bool modem_cmd(const char *cmd, char *resp, size_t size, int timeout_ms)
{
    bool got = modem_send_at(cmd, resp, size, timeout_ms);
    printf(">> %s\n<< [%s]\n", cmd, got ? resp : "(nothing)");
    return got && strstr(resp, "OK") != NULL;
}

static void modem_pwrkey_pulse(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << MODEM_PWRKEY_GPIO,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));

    gpio_set_level(MODEM_PWRKEY_GPIO, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(MODEM_PWRKEY_GPIO, 1);
    vTaskDelay(pdMS_TO_TICKS(1000));
    gpio_set_level(MODEM_PWRKEY_GPIO, 0);
}

    static bool modem_send_at(const char *cmd, char *resp, size_t resp_size, int timeout_ms)
{
    uart_flush_input(MODEM_UART_PORT);

    uart_write_bytes(MODEM_UART_PORT, cmd, strlen(cmd));
    uart_write_bytes(MODEM_UART_PORT, "\r\n", 2);

    int len = uart_read_bytes(MODEM_UART_PORT, (uint8_t *)resp, resp_size - 1,
                              pdMS_TO_TICKS(timeout_ms));
    if (len <= 0) {
        resp[0] = '\0';
        return false;
    }
    resp[len] = '\0';
    return true;
}

static void modem_uart_init(void)
{
    uart_config_t cfg = {
        .baud_rate  = MODEM_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(MODEM_UART_PORT, MODEM_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(MODEM_UART_PORT, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(MODEM_UART_PORT, MODEM_TX_GPIO, MODEM_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

