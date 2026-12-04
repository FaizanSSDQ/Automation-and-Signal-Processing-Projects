/*
 * ble_nus.c -- NimBLE peripheral exposing the Nordic UART Service (NUS).
 *
 * The same UUIDs and the same text commands as the CellWatch (nRF54) build,
 * so nRF Connect, LightBlue or tools/cw_decode.py work with both boards.
 * Bonding with LE Secure Connections (Just Works: the board has no display),
 * bonds kept in NVS. Replies are notifications split into (MTU - 3) chunks.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "mbm.h"

#include <errno.h>
#include <string.h>

#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (231 of 257 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
int ble_nus_forget_bonds(void)
{
	if (conn_handle != BLE_HS_CONN_HANDLE_NONE) {
		ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
	}
	return ble_store_clear();
}
