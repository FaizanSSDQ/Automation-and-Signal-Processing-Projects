/*
 * app.c -- the CellWatch application: one event loop owns all decisions.
 *
 * Interrupts and other threads never act directly; they post an event:
 *
 *   EV_COMMAND  text written by the phone (BLE RX)
 *   EV_ALERT    a MAX17262 pulled its ALRT line
 *   EV_BUTTON   short / long press
 *   EV_STREAM   live-stream timer
 *   EV_WIFI     the Wi-Fi thread finished a session
 *
 * Between events the thread sleeps until the next scheduled snapshot or
 * upload retry (cw_sched), so the CPU is idle almost all the time and the
 * nRF54LM20A stays in System ON idle at a few microamps. Every snapshot also
 * feeds the on-device AI (cw_ai) of each slot.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cellwatch.h"

#include "cw_ai.h"
#include "cw_protocol.h"
#include "cw_sched.h"

#include <stdio.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

#define LOOP_MAX_SLEEP_S   10u     /* wake at least this often to feed the WDT */
#define APP_WDT_TIMEOUT_MS 30000u

enum ev_type { EV_COMMAND, EV_ALERT, EV_BUTTON, EV_STREAM, EV_WIFI };
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (504 of 560 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	LOG_INF("device %s, boot snapshot #%u, logging every %lus", dev_id, seq,
		(unsigned long)cfg.log_interval_s);
	(void)start_upload(WIFI_JOB_UPLOAD);

	struct app_event ev;
	while (true) {
		uint32_t sleep_s = MIN(cw_sched_next_wake(&sched, now_s()), LOOP_MAX_SLEEP_S);
		if (k_msgq_get(&evq, &ev, K_SECONDS(sleep_s)) == 0) {
			dispatch(&ev);
		}
		periodic();
		if (wdt >= 0) {
			task_wdt_feed(wdt);
		}
	}
}
