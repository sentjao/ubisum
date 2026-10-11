#include <cstring>
#include "pmu.h"
#include "driver/i2c_master.h"
#include "XPowersLib.h"

#define XPOWERS_CHIP_AXP2101
#define PMU_I2C_ADDR   0x34
#define PMU_I2C_FREQ   100000

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;

const int PMU_SDA_GPIO =15;
const int PMU_SCL_GPIO =7;

static XPowersAXP2101 s_pmu;

bool pmu_init(void)
{
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port   = I2C_NUM_0;
    bus_cfg.sda_io_num = (gpio_num_t)PMU_SDA_GPIO;
    bus_cfg.scl_io_num = (gpio_num_t)PMU_SCL_GPIO;
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;

    if (i2c_new_master_bus(&bus_cfg, &s_bus) != ESP_OK) {
        return false;
    }

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address  = PMU_I2C_ADDR;
    dev_cfg.scl_speed_hz    = PMU_I2C_FREQ;
    
    if (i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev) != ESP_OK) {
        return false;
    }
    
    return s_pmu.begin(PMU_I2C_ADDR, pmu_cb_read, pmu_cb_write);
}

bool pmu_read_reg(uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, value, 1, 100) == ESP_OK;
}

static int pmu_cb_read(uint8_t devAddr, uint8_t regAddr, uint8_t *data, uint8_t len)
{
    (void)devAddr;
    return i2c_master_transmit_receive(s_dev, &regAddr, 1, data, len, 100) == ESP_OK ? 0 : -1;
}

static int pmu_cb_write(uint8_t devAddr, uint8_t regAddr, uint8_t *data, uint8_t len)
{
    (void)devAddr;
    uint8_t buf[32];
    if ((size_t)len + 1 > sizeof(buf)) return -1;
    buf[0] = regAddr;
    memcpy(&buf[1], data, len);
    return i2c_master_transmit(s_dev, buf, len + 1, 100) == ESP_OK ? 0 : -1;
}

void pmu_power_up_unused(void)
{
    s_pmu.enableDC2();
    s_pmu.enableDC4();
    s_pmu.enableDC5();
    s_pmu.enableALDO1();
    s_pmu.enableALDO2();
    s_pmu.enableALDO3();
    s_pmu.enableALDO4();
    s_pmu.enableBLDO1();
    s_pmu.enableBLDO2();
    s_pmu.enableCPUSLDO();
    s_pmu.enableDLDO1();
    s_pmu.enableDLDO2();
    s_pmu.enableBLDO1();
    s_pmu.enableDC3();
    s_pmu.enableTSPinMeasure();

    s_pmu.enableVbusVoltageMeasure();
    s_pmu.enableBattVoltageMeasure();
    s_pmu.enableSystemVoltageMeasure();
    s_pmu.enableTemperatureMeasure();
}

void pmu_power_down_unused(void)
{
    s_pmu.disableDC2();
    s_pmu.disableDC4();
    s_pmu.disableDC5();
    s_pmu.disableALDO1();
    s_pmu.disableALDO2();
    s_pmu.disableALDO3();
    s_pmu.disableALDO4();
    s_pmu.disableBLDO1();
    s_pmu.disableBLDO2();
    s_pmu.disableCPUSLDO();
    s_pmu.disableDLDO1();
    s_pmu.disableDLDO2();
    s_pmu.enableBLDO1();
    s_pmu.disableDC3();
    s_pmu.disableTSPinMeasure();
    s_pmu.clearIrqStatus();

    s_pmu.disableVbusVoltageMeasure();
    s_pmu.disableBattVoltageMeasure();
    s_pmu.disableSystemVoltageMeasure();
    s_pmu.disableTemperatureMeasure();
}

void pmu_modem_power(bool on)
{
    if (on) {
        s_pmu.setDC3Voltage(3000);   // 3.0 В, рабочее для SIM7080G
        s_pmu.enableDC3();
    } else {
        s_pmu.disableDC3();
    }
}
