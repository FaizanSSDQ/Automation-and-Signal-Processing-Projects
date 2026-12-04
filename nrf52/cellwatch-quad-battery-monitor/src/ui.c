/*
 * ui.c -- one status LED and one button.
 *
 *   short press (< 3 s)  take a snapshot and upload now
 *   long press  (>= 5 s) forget all BLE bonds (re-pair a new phone)
 *
 *   LED: 1 blink BLE connected, 2 upload ok, 3 battery alert, 5 upload failed
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (80 of 89 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	return gpio_pin_interrupt_configure_dt(&btn, GPIO_INT_EDGE_BOTH);
}
