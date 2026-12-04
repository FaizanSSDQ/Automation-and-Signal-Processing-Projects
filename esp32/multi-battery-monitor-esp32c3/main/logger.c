/*
 * logger.c -- store-and-forward ring of snapshots (FreeRTOS mutex).
 *
 * 288 snapshots x 168 B = 48 KB: three days of 15-minute data. The ESP32-C3
 * has 400 KB SRAM, but Wi-Fi, BLE and TLS use most of it, so the ring is
 * smaller than on the nRF54LM20A version.
 *
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (88 of 98 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	cw_ring_commit(&ring, (uint16_t)n);
	xSemaphoreGive(lock);
}
