/*
 * cw_ai.c -- online battery learners (see cw_ai.h).
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cw_ai.h"

#include <math.h>
#include <string.h>

#define HOLT_ALPHA      0.5f     /* level smoothing                           */
#define HOLT_BETA       0.3f     /* trend smoothing                           */
#define RLS_LAMBDA      0.98f    /* forgetting factor: ~50-sample memory      */
#define RLS_MIN_DI_A    0.020f   /* need a 20 mA current step to learn R      */
#define RLS_MIN_UPDATES 3u
#define STAT_MIN_N      10u      /* samples before z-scores are trusted       */
#define AGE_MIN_POINTS  5u
#define AGE_STEP_CYCLES 0.5f
#define IDLE_SD_LIMIT   0.5f     /* %/h lost while idle = abnormal            */
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (257 of 285 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	s->have_prev = true;
	s->prev_t_s = t_s;
	s->prev_soc = soc;
	s->prev_v = v;
	s->prev_i = i;
	s->prev_temp = temp;
	s->prev_status = (char)rec->status;
}
