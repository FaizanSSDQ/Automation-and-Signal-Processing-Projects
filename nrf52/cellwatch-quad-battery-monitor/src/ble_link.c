/*
 * ble_link.c -- BLE peripheral with the Nordic UART Service (NUS).
 *
 * Commands arrive as text on the NUS RX characteristic and replies leave as
 * notifications on NUS TX, split into (MTU - 3) byte chunks when the phone
 * negotiated a small MTU. Advertising uses a slow 1 s interval: the device
 * is a monitor that is checked occasionally, so the radio should cost
 * microamps, not milliamps.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cellwatch.h"
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (158 of 176 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	if (current_conn) {
		bt_conn_disconnect(current_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	}
	return bt_unpair(BT_ID_DEFAULT, BT_ADDR_LE_ANY);
}
