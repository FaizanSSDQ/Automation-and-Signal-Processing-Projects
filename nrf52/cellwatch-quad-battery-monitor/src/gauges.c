/*
 * gauges.c -- the four MAX17262 fuel gauges.
 *
 * Every MAX17262 answers at the fixed I2C address 0x36, so four of them can
 * not share one bus. The board puts a TCA9548A 1-to-8 I2C switch between the
 * nRF54LM20A and the gauges; Zephyr's in-tree ti,tca9548a driver exposes each
 * switch channel as its own I2C bus device (cw_slot0..3 in the devicetree)
 * and selects the right channel, under a lock, for every transfer.
 *
 * Each gauge's open-drain ALRT pin goes to its own nRF54LM20A GPIO, so a battery
 * crossing a threshold (low SOC, voltage, temperature) wakes the system
 * instead of being found at the next 15-minute poll.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cellwatch.h"

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (261 of 290 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	gpio_add_callback(alrt[0].port, &alrt_cb_data);
	for (uint8_t s = 0; s < CW_NUM_SLOTS; s++) {
		gauges_alert_irq_enable(s, true);
	}

	LOG_INF("%d/%u gauges online", online, CW_NUM_SLOTS);
	return online;
}
