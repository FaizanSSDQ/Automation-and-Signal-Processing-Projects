/*
 * app.c -- the application task: one event loop owns all decisions.
 *
 * ISRs, the NimBLE host task and the cloud task only post events to a
 * FreeRTOS queue. Between events the task blocks until the next snapshot or
 * upload retry is due (cw_sched), at most 10 s so the task watchdog is fed.
 * Every snapshot also feeds the on-device AI (cw_ai) of each slot.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "mbm.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "cw_ai.h"
#include "cw_protocol.h"
#include "cw_sched.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/timers.h"

static const char *TAG = "app";

#define LOOP_MAX_SLEEP_S 10u

enum ev_type { EV_COMMAND, EV_ALERT, EV_BUTTON, EV_STREAM, EV_CLOUD };

typedef struct {
	uint8_t type;
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (472 of 524 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	for (uint8_t i = 0; i < CW_NUM_SLOTS; i++) {
		cw_ai_init(&ai_state[i]);
	}
	(void)storage_load(&cfg);

	gpio_install_isr_service(0);   /* shared by gauges.c and ui.c */
	(void)gauges_init(&cfg, on_alert);
	(void)ui_init(on_button);
	(void)cloud_init(dev_id, on_cloud_done);
	cloud_apply_config(&cfg);
	(void)ble_nus_init(CONFIG_MBM_BLE_NAME, on_ble_command);
	(void)web_start();

	xTaskCreate(app_task, "app", 6144, NULL, 5, NULL);
}
