/*
 * rail_guard.c -- hardware-enforced power budget for the Wi-Fi module
 *                 (nRF54LM20A: GRTC + DPPI + GPIOTE).
 *
 * WHY THIS IS AN nRF54 FEATURE
 * ----------------------------
 * The Wi-Fi module draws 80-350 mA while it is on; the rest of the board
 * draws microamps. A firmware bug, a hung AT exchange or a hard fault that
 * leaves the module powered would drain a battery-backed board in hours.
 *
 * Nordic's DPPI (Distributed Programmable Peripheral Interconnect) lets one
 * peripheral's EVENT trigger another peripheral's TASK in hardware, with no
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (148 of 164 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
uint32_t rail_guard_trip_count(void)
{
	return trip_count;
}
