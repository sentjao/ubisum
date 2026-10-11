#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" 
{
#endif
bool pmu_init(void);
bool pmu_read_reg(uint8_t reg, uint8_t *value);
void pmu_power_down_unused(void);
void pmu_power_up_unused(void);
void pmu_modem_power(bool on);
static int pmu_cb_read(uint8_t devAddr, uint8_t regAddr, uint8_t *data, uint8_t len);
static int pmu_cb_write(uint8_t devAddr, uint8_t regAddr, uint8_t *data, uint8_t len);
#ifdef __cplusplus
}
#endif
