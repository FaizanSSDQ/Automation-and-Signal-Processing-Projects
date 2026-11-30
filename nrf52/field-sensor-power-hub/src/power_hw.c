/**
 * Power stage: TP4586 boost control and the two port load switches.
 *
 * TP4586 output-state truth table (datasheet V1.2, "EN and COM control"):
 *
 *   EN  COM  VOL/VOR             battery standby
 *   H   H    0 V (pulled down)   0.8 uA      <- hub idle: sensors fully off
 *   L   H    5 V, always on      (active)    <- any port scheduled
 *   H   L    high impedance      0.8 uA
 *   L   L    load auto-detect    0.8 uA      (not used: the hub decides, not the load)
 *
 * VOL feeds port A and VOR feeds port B, each through a TPS22918 load switch,
 * so a port can be powered on its own while the other stays dark. The
 * TP4586's own per-output 250 mA / 8 ms latch stays in place as the hardware
 * backstop; opening the load switch is what "removes the load" and re-arms it.
 *
 * Ordering: switches open before the rail goes down; the rail comes up first
 * and the core waits for it to settle before it closes a switch.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "hub_app.h"

LOG_MODULE_REGISTER(power_hw, LOG_LEVEL_INF);

#define USER_NODE DT_PATH(zephyr_user)

static const struct gpio_dt_spec tp_en = GPIO_DT_SPEC_GET(USER_NODE, tp4586_en_gpios);
static const struct gpio_dt_spec tp_com = GPIO_DT_SPEC_GET(USER_NODE, tp4586_com_gpios);
static const struct gpio_dt_spec port_sw[FP_PORT_COUNT] = {
	GPIO_DT_SPEC_GET_BY_IDX(USER_NODE, port_switch_gpios, 0),
	GPIO_DT_SPEC_GET_BY_IDX(USER_NODE, port_switch_gpios, 1),
};

static bool rail_state;
static bool sw_state[FP_PORT_COUNT];

int power_hw_init(void)
{
	for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
		if (!gpio_is_ready_dt(&port_sw[i]) ||
		    gpio_pin_configure_dt(&port_sw[i], GPIO_OUTPUT_INACTIVE) != 0) {
			return -ENODEV;
		}
	}
	/* EN=H, COM=H: outputs held at 0 V, TP4586 in standby */
	if (!gpio_is_ready_dt(&tp_en) || !gpio_is_ready_dt(&tp_com) ||
	    gpio_pin_configure_dt(&tp_com, GPIO_OUTPUT_ACTIVE) != 0 ||
	    gpio_pin_configure_dt(&tp_en, GPIO_OUTPUT_ACTIVE) != 0) {
		return -ENODEV;
	}
	rail_state = false;
	return 0;
}

void power_hw_apply(const fp_outputs_t *o)
{
	/* 1. open any switch that must open, before the rail can drop */
	for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
		if (sw_state[i] && !o->sw[i]) {
			gpio_pin_set_dt(&port_sw[i], 0);
			sw_state[i] = false;
		}
	}
	/* 2. rail */
	if (o->rail_on != rail_state) {
		gpio_pin_set_dt(&tp_en, o->rail_on ? 0 : 1); /* EN low = boost enabled (COM stays high) */
		rail_state = o->rail_on;
		LOG_DBG("rail %s", rail_state ? "on" : "off");
	}
	/* 3. close switches (the core only asks once the rail has settled) */
	for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
		if (!sw_state[i] && o->sw[i] && rail_state) {
			gpio_pin_set_dt(&port_sw[i], 1);
			sw_state[i] = true;
		}
	}
}
