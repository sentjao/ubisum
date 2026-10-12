#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool pmu_init(void);
bool pmu_read_reg(uint8_t reg, uint8_t *value);

#ifdef __cplusplus
}
#endif