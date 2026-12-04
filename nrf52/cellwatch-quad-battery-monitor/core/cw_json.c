/*
 * cw_json.c -- allocation-free JSON writer for the Firebase upload body.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "cw_json.h"

#include <errno.h>
#include <string.h>

typedef struct {
	char  *buf;
	size_t cap;
	size_t len;
	bool   overflow;
} jw_t;

static void jw_raw(jw_t *w, const char *s)
{
	size_t n = strlen(s);
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (262 of 291 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	if (w.overflow) {
		return -ENOSPC;
	}
	if (new_head != NULL) {
		memcpy(new_head, head, CW_HASH_LEN);
	}
	return (int)w.len;
}
