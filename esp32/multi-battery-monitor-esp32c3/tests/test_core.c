/*
 * test_core.c -- host unit tests for the portable battery core.
 *
 *   make test         (any C11 compiler: gcc, clang, MinGW)
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "../components/battery_core/cw_ai.h"
#include "../components/battery_core/cw_canon.h"
#include "../components/battery_core/cw_config.h"
#include "../components/battery_core/cw_gauge.h"
#include "../components/battery_core/cw_json.h"
#include "../components/battery_core/cw_log_ring.h"
#include "../components/battery_core/cw_protocol.h"
#include "../components/battery_core/cw_sched.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
static int failures;

#define CHECK(cond)                                                              \
	do {                                                                     \
		checks++;                                                        \
		if (!(cond)) {                                                   \
			failures++;                                              \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
		}                                                                \
	} while (0)

#define CHECK_EQ(a, b)                                                           \
	do {                                                                     \
		long long _a = (long long)(a), _b = (long long)(b);              \
		checks++;                                                        \
		if (_a != _b) {                                                  \
			failures++;                                              \
			printf("FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__,  \
			       __LINE__, #a, _a, _b);                            \
		}                                                                \
	} while (0)

static int parse(const char *s, cw_request_t *r)
{
	return cw_parse_command(s, strlen(s), r);
}

/* ------------------------------------------------------------------ CRC */
static void test_crc(void)
{
	CHECK_EQ(cw_crc16((const uint8_t *)"123456789", 9), 0x29B1);
	CHECK_EQ(cw_crc16((const uint8_t *)"", 0), 0xFFFF);
	uint8_t a = 0x00;
	CHECK_EQ(cw_crc16(&a, 1), 0xE1F0);
}

/* -------------------------------------------------------------- parsing */
static void test_parse_reads(void)
{
	cw_request_t r;
	CHECK_EQ(parse("ga", &r), 0);
	CHECK_EQ(r.cmd, CW_CMD_GET_RECORDS);
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (824 of 916 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//

int main(void)
{
	test_canon();
	test_json_chain();
	test_ai_stats();
	test_ai_forecast();
	test_ai_resistance();
	test_ai_ageing();
	test_ai_self_discharge_and_heat();
	test_parse_ai_and_key();
	test_crc();
	test_parse_reads();
	test_parse_stream_and_log();
	test_parse_config();
	test_frames();
	test_gauge_decode();
	test_gauge_registers();
	test_ring();
	test_json();
	test_sched();
	test_config();
	test_day_offline_then_upload();

	printf("%d checks, %d failures\n", checks, failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
