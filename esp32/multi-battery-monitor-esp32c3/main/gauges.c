/*
 * gauges.c -- four MAX17262 fuel gauges behind a TCA9548A, ESP-IDF I2C master.
 *
 * Every MAX17262 answers at 0x36, so each sits on its own TCA9548A channel.
 * ESP-IDF has no I2C-mux driver, so this file selects the channel itself:
 * the switch (0x70) and "the gauge" (0x36) are two device handles on one
 * bus, and a mutex keeps select + register access atomic.
 *
 * The ESP32-C3 has only a handful of free GPIOs, so the four open-drain ALRT
 * outputs are wired together (wired-OR) onto one input. When it fires, the
 * app reads every gauge; the STATUS alert bits tell which slot raised it.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "mbm.h"

#include <errno.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (277 of 308 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
		.pull_up_en = GPIO_PULLUP_ENABLE,
		.intr_type = GPIO_INTR_NEGEDGE,
	};
	gpio_config(&al);
	gpio_isr_handler_add(CONFIG_MBM_PIN_ALRT, alrt_isr, NULL);   /* ISR service: app.c */

	ESP_LOGI(TAG, "%d/%u gauges online", online, (unsigned)CW_NUM_SLOTS);
	return online;
}
