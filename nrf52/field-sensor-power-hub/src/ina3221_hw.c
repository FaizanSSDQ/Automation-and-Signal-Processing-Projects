/**
 * INA3221 on I2C: three channels, two operating modes.
 *
 *  idle  power-down (0.5 uA typ). Each battery reading is a single-shot
 *        conversion of channel 3 only, 16 averages, then the part idles again.
 *  fast  continuous conversion of all three channels (4 averages, 332 us
 *        conversion times: a fresh set every ~8 ms) with the critical-alert
 *        comparator armed on the two port channels at 1.25x the software
 *        limit. A hard fault pulls the alert pin low within one conversion;
 *        the ISR wakes the main loop, which reads the per-channel flags.
 *
 *   channel 1  port A, 100 mOhm shunt (0.4 mA/count, 1.6 A full scale)
 *   channel 2  port B, 100 mOhm shunt
 *   channel 3  battery, 50 mOhm shunt, IN+ on the cell side: + = discharge
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/logging/log.h>

#include "hub_app.h"

LOG_MODULE_REGISTER(ina3221, LOG_LEVEL_INF);

#define RSHUNT_PORT_MOHM 100u
#define RSHUNT_BAT_MOHM 50u
#define AVG_4 1u
#define AVG_16 2u
#define CT_332US 2u
#define CT_1100US 4u

static const struct i2c_dt_spec ina = I2C_DT_SPEC_GET(DT_NODELABEL(ina3221));
static const struct gpio_dt_spec alert = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), ina_alert_gpios);
static struct gpio_callback alert_cb;
static bool present;

static int reg_read(uint8_t reg, uint16_t *val)
{
	uint8_t b[2];
	const int rc = i2c_write_read_dt(&ina, &reg, 1, b, sizeof b);
	*val = (uint16_t)((b[0] << 8) | b[1]); /* registers are big-endian */
	return rc;
}

static int reg_write(uint8_t reg, uint16_t val)
{
	const uint8_t b[3] = {reg, (uint8_t)(val >> 8), (uint8_t)val};
	return i2c_write_dt(&ina, b, sizeof b);
}

static void alert_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);
	k_sem_give(&wake_sem);
}

int ina_hw_init(void)
{
	uint16_t manuf = 0, die = 0;
	if (!i2c_is_ready_dt(&ina) || reg_read(FP_INA_REG_MANUF, &manuf) != 0 ||
	    reg_read(FP_INA_REG_DIE, &die) != 0) {
		LOG_ERR("INA3221 not responding");
		return -ENODEV;
	}
	if (manuf != FP_INA_MANUF_ID || die != FP_INA_DIE_ID) {
		LOG_ERR("unexpected IDs 0x%04x/0x%04x", manuf, die);
		return -ENODEV;
	}
	present = true;
	(void)reg_write(FP_INA_REG_CONFIG, fp_ina_config(0, 0, 0, 0, FP_INA_MODE_POWER_DOWN));

	if (gpio_is_ready_dt(&alert) && gpio_pin_configure_dt(&alert, GPIO_INPUT) == 0 &&
	    gpio_pin_interrupt_configure_dt(&alert, GPIO_INT_EDGE_TO_ACTIVE) == 0) {
		gpio_init_callback(&alert_cb, alert_isr, BIT(alert.pin));
		gpio_add_callback(alert.port, &alert_cb);
	} else {
		LOG_WRN("critical-alert pin unavailable; software limit only");
	}
	return 0;
}

int ina_hw_set_fast(bool fast, const uint16_t limit_ma[FP_PORT_COUNT])
{
	if (!present) {
		return -ENODEV;
	}
	int rc = 0;
	for (unsigned ch = 0; ch < FP_PORT_COUNT; ch++) {
		const uint16_t lim = fast ? (uint16_t)(limit_ma[ch] + limit_ma[ch] / 4u) : 0xFFFFu;
		rc |= reg_write(FP_INA_REG_CRIT(ch), fp_ina_crit_limit_raw(lim, RSHUNT_PORT_MOHM));
	}
	const uint16_t cfg = fast ? fp_ina_config(7, AVG_4, CT_332US, CT_332US, FP_INA_MODE_CONT_SHUNT_BUS)
				  : fp_ina_config(0, 0, 0, 0, FP_INA_MODE_POWER_DOWN);
	rc |= reg_write(FP_INA_REG_CONFIG, cfg);
	return rc ? -EIO : 0;
}

static int read_channel(unsigned ch, uint16_t rshunt_mohm, int32_t *ma, uint16_t *mv)
{
	uint16_t sh, bus;
	if (reg_read(FP_INA_REG_SHUNT(ch), &sh) != 0 || reg_read(FP_INA_REG_BUS(ch), &bus) != 0) {
		return -EIO;
	}
	*ma = fp_ina_current_ma(fp_ina_shunt_uv(sh), rshunt_mohm);
	*mv = fp_ina_bus_mv(bus);
	return 0;
}

int ina_hw_read(bool fast, fp_meas_t *m)
{
	*m = (fp_meas_t){0};
	if (!present) {
		return -ENODEV;
	}
	uint16_t mask = 0;
	if (!fast) {
		/* one battery reading, then the INA3221 drops back to power-down */
		if (reg_write(FP_INA_REG_CONFIG,
			      fp_ina_config(4, AVG_16, CT_1100US, CT_1100US, FP_INA_MODE_SINGLE_SHUNT_BUS)) != 0) {
			return -EIO;
		}
		for (int i = 0; i < 12; i++) { /* 16 x (1.1 + 1.1) ms = 35 ms */
			k_msleep(5);
			if (reg_read(FP_INA_REG_MASK, &mask) == 0 && (mask & FP_INA_MASK_CVRF)) {
				break;
			}
		}
		for (unsigned ch = 0; ch < FP_PORT_COUNT; ch++) {
			m->port[ch].valid = true; /* ports are off and switched to 0 V */
		}
	} else {
		for (unsigned ch = 0; ch < FP_PORT_COUNT; ch++) {
			if (read_channel(ch, RSHUNT_PORT_MOHM, &m->port[ch].ma, &m->port[ch].mv) != 0) {
				return -EIO;
			}
			m->port[ch].valid = true;
		}
		if (reg_read(FP_INA_REG_MASK, &mask) != 0) { /* reading clears the flags */
			return -EIO;
		}
		for (unsigned ch = 0; ch < FP_PORT_COUNT; ch++) {
			m->alert[ch] = (mask & FP_INA_MASK_CF(ch)) != 0u;
		}
	}
	if (read_channel(2, RSHUNT_BAT_MOHM, &m->bat_ma, &m->bat_mv) != 0) {
		return -EIO;
	}
	m->valid = true;
	return 0;
}
