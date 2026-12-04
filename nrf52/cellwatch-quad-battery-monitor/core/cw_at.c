/*
 * cw_at.c -- ESP-AT helpers.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cw_at.h"

#include <errno.h>
#include <string.h>

static bool starts(const char *s, const char *prefix)
{
	return strncmp(s, prefix, strlen(prefix)) == 0;
}

cw_at_line_t cw_at_classify(const char *line)
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (218 of 242 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	if (year < 2024u) {
		return -EAGAIN;  /* module still reports its 1970 boot clock */
	}
	int32_t days = cw_days_from_civil((int32_t)year, mon, day);
	*epoch = (uint32_t)days * 86400u + hh * 3600u + mm * 60u + ss;
	return 0;
}
