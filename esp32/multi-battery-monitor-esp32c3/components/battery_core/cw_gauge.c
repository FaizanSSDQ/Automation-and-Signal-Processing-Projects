/*
 * cw_gauge.c -- MAX17262 unit conversions and configuration register values.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cw_gauge.h"

#include <string.h>

static int16_t clamp_i16(int32_t v)
{
	if (v > INT16_MAX) {
		return INT16_MAX;
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (175 of 194 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	win->v_min_mv = 3000u;   /* deep discharge                           */
	win->v_max_mv = 4300u;   /* over-charge for a 4.2 V Li-ion cell      */
	win->t_min_c = -10;
	win->t_max_c = 60;
}
