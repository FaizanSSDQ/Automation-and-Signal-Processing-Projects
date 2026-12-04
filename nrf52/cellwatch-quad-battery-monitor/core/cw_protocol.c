/*
 * cw_protocol.c -- command parser, CRC and frame builders.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cw_protocol.h"

#include <errno.h>
#include <string.h>

_Static_assert(sizeof(cw_record_t) == 28, "record must stay 28 bytes on the wire");
_Static_assert(sizeof(cw_frame_header_t) == 12, "header must stay 12 bytes");
_Static_assert(sizeof(cw_error_t) == 4, "error payload must stay 4 bytes");

uint16_t cw_crc16(const uint8_t *data, size_t len)
{
	uint16_t crc = 0xFFFFu;
	for (size_t i = 0; i < len; i++) {
		crc ^= (uint16_t)((uint16_t)data[i] << 8);
		for (int b = 0; b < 8; b++) {
			crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
		}
	}
	return crc;
}
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (329 of 365 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
		return -EBADMSG;
	}
	return (int)h.payload_len;
}

const char *cw_help_text(void)
{
	return "g1-g4 ga | gd1-gd4 gda | gs<ms> gx | li<s> l? ln | "
	       "ws<ssid> wp<pass> fh<host> fk<key> wt | dc<n>=<mAh> al<pct> | ai1-ai4 aia | k? c? h";
}
