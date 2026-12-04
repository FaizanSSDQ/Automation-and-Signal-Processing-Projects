/*
 * wifi_esp_at.c -- Wi-Fi uplink through an ESP32-C3-MINI-1 running ESP-AT.
 *
 * The Wi-Fi module is a powered-down peripheral, not a co-processor that is
 * always on. One session:
 *
 *   rail on (PPI guard armed) -> wait "ready" -> ATE0, AT+CWMODE=1
 *   -> AT+CWJAP (join)        -> AT+CIPSNTPCFG / AT+CIPSNTPTIME? (UTC time)
 *   -> repeat: build JSON batch, AT+HTTPCPOST, '>' prompt, body, SEND OK,
 *              commit the batch in the log ring
 *   -> rail off
 *
 * The thread never holds the rail longer than CW_WIFI_SOFT_BUDGET_MS; if it
 * hangs anyway, rail_guard.c cuts the power in hardware at
 * CW_WIFI_HARD_LIMIT_MS. The UART is suspended (pins parked) while the
 * module is off, so the nRF54LM20A never back-powers it through its RX pin.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cellwatch.h"

#include "cw_at.h"

#include <stdio.h>
#include <string.h>
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (323 of 359 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	strncpy(dev_id, id, sizeof(dev_id) - 1u);
	dev_id[sizeof(dev_id) - 1u] = '\0';
	k_sem_give(&job_sem);
	return 0;
}

bool wifi_busy(void)
{
	return atomic_get(&busy) != 0;
}
