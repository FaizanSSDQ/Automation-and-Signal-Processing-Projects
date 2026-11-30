/**
 * FieldPower: BLE field sensor power hub on nRF52840 + TP4586.
 *
 * One loop, paced by the core:
 *   measure (INA3221) -> fp_hub_step() -> apply outputs -> publish -> sleep
 * While a port is powered the loop runs every 10 ms. Otherwise it sleeps
 * until the next schedule edge, a back-off retry or the 60 s battery
 * reading, and the INA3221 and the TP4586 both sit in standby. BLE writes,
 * the test button and the INA3221 alert pin end the sleep early.
 *
 * Button 1 on the DK powers both ports for 60 s: a field check that the
 * sensors respond, without a phone.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "hub_app.h"

LOG_MODULE_REGISTER(fieldpower, LOG_LEVEL_INF);

#define IDLE_SAMPLE_MS 60000u
#define CONNECTED_SAMPLE_MS 1000u
#define TEST_BUTTON_S 60u

fp_hub_t g_hub;
K_MUTEX_DEFINE(hub_lock);
K_SEM_DEFINE(wake_sem, 0, 1);
atomic_t save_pending;

static atomic_t clock_offset_s;
static atomic_t button_pressed;

uint32_t app_clock_s(uint32_t now_ms)
{
	return now_ms / 1000u + (uint32_t)atomic_get(&clock_offset_s);
}

void app_set_clock(uint32_t clock_s)
{
	atomic_set(&clock_offset_s, (atomic_val_t)(clock_s - k_uptime_get_32() / 1000u));
}

#if DT_NODE_EXISTS(DT_ALIAS(sw0))
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static struct gpio_callback button_cb;

static void button_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);
	atomic_set(&button_pressed, 1);
	k_sem_give(&wake_sem);
}

static void button_init(void)
{
	if (gpio_is_ready_dt(&button) && gpio_pin_configure_dt(&button, GPIO_INPUT) == 0 &&
	    gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE) == 0) {
		gpio_init_callback(&button_cb, button_isr, BIT(button.pin));
		gpio_add_callback(button.port, &button_cb);
	}
}
#else
static void button_init(void)
{
}
#endif

static void default_schedules(void)
{
	/* Port A: air-quality sensor, 60 s every 10 min. Port B: data logger/modem,
	 * 2 min every 15 min, staggered by 5 min and treated as critical. */
	const fp_schedule_t a = {.mode = FP_SCHED_PERIODIC, .priority = 1, .limit_ma = 200,
				 .period_s = 600, .on_s = 60, .offset_s = 0};
	const fp_schedule_t b = {.mode = FP_SCHED_PERIODIC, .priority = 0, .limit_ma = 200,
				 .period_s = 900, .on_s = 120, .offset_s = 300};
	(void)fp_hub_set_schedule(&g_hub, 0, &a);
	(void)fp_hub_set_schedule(&g_hub, 1, &b);
}

static void log_transitions(const uint8_t prev[FP_PORT_COUNT])
{
	for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
		const fp_port_t *p = &g_hub.port[i];
		if (p->state == prev[i]) {
			continue;
		}
		if (p->state == FP_PORT_BACKOFF || p->state == FP_PORT_LOCKOUT) {
			LOG_WRN("port %c %s (fault %u, %u in a row)", 'A' + i, fp_port_state_name(p->state),
				p->last_fault, p->consecutive_faults);
		} else {
			LOG_INF("port %c %s", 'A' + i, fp_port_state_name(p->state));
		}
	}
}

int main(void)
{
	fp_meas_t m;
	bool fast = false;
	uint32_t last_publish = 0;
	uint8_t prev_state[FP_PORT_COUNT] = {0};
	uint8_t shed_prev = 0;

	if (power_hw_init() != 0) {
		LOG_ERR("power stage GPIOs not ready");
		return 0;
	}
	if (ina_hw_init() != 0) {
		LOG_WRN("running without measurements: TP4586 latch is the only protection");
	}
	(void)ina_hw_read(false, &m);
	fp_hub_init(&g_hub, m.valid ? m.bat_mv : 3700u);
	default_schedules();
	if (storage_load() != 0) {
		LOG_WRN("settings unavailable, using default schedules");
	}
	button_init();
	if (ble_hub_init() != 0) {
		LOG_ERR("Bluetooth init failed");
	}
	LOG_INF("FieldPower hub up, battery %u mV, SoC %u %%", m.bat_mv, fp_soc_percent(&g_hub.energy));

	for (;;) {
		const uint32_t now = k_uptime_get_32();
		const uint32_t clock = app_clock_s(now);
		(void)ina_hw_read(fast, &m);

		k_mutex_lock(&hub_lock, K_FOREVER);
		if (atomic_cas(&button_pressed, 1, 0)) {
			for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
				fp_hub_power_now(&g_hub, i, now, TEST_BUTTON_S);
			}
			LOG_INF("test button: both ports on for %u s", TEST_BUTTON_S);
		}
		const fp_outputs_t out = fp_hub_step(&g_hub, now, clock, &m);
		const uint32_t idle = ble_hub_connected() ? CONNECTED_SAMPLE_MS : IDLE_SAMPLE_MS;
		uint32_t sleep_ms = fp_hub_sleep_ms(&g_hub, now, clock, idle);
		uint16_t limits[FP_PORT_COUNT];
		for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
			limits[i] = g_hub.sched[i].limit_ma;
		}
		log_transitions(prev_state);
		for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
			prev_state[i] = g_hub.port[i].state;
		}
		if (g_hub.shed_level != shed_prev) {
			LOG_WRN("load shedding level %u (battery %u mV)", g_hub.shed_level, m.bat_mv);
			shed_prev = g_hub.shed_level;
		}
		uint8_t pkt[FP_TELEMETRY_LEN];
		const bool publish = (uint32_t)(now - last_publish) >= 1000u;
		if (publish) {
			fp_encode_telemetry(&g_hub, now / 1000u, &m, pkt, sizeof pkt);
		}
		k_mutex_unlock(&hub_lock);

		power_hw_apply(&out);
		if (out.fast_sampling != fast) {
			fast = out.fast_sampling;
			(void)ina_hw_set_fast(fast, limits);
		}
		if (publish) {
			ble_hub_publish(pkt, sizeof pkt);
			last_publish = now;
		}
		for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
			if (atomic_test_and_clear_bit(&save_pending, i) && storage_save_schedule(i) != 0) {
				LOG_WRN("could not store schedule %u", i);
			}
		}
		if (sleep_ms > 0u) {
			(void)k_sem_take(&wake_sem, K_MSEC(sleep_ms));
		}
	}
	return 0;
}
