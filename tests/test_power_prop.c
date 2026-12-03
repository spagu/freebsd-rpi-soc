/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpipower/rpipower_prop.c. */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "rpipower_prop.h"

static void
testBuild(void)
{
	uint32_t v[RPIPOWER_VAL_WORDS];

	CHECK(RPIPOWER_TAG_GET_POWER_STATE == 0x00020001u);
	CHECK(RPIPOWER_TAG_SET_POWER_STATE == 0x00028001u);
	CHECK(RPIPOWER_TAG_GET_TIMING == 0x00020002u);

	rpipowerPropGetState(v, 3);
	CHECK(v[0] == 3 && v[1] == RPIPOWER_SENTINEL);
	rpipowerPropGetTiming(v, 5);
	CHECK(v[0] == 5 && v[1] == RPIPOWER_SENTINEL);

	rpipowerPropSetState(v, 4, true, true);
	CHECK(v[0] == 4 && v[1] == 3);
	rpipowerPropSetState(v, 4, true, false);
	CHECK(v[1] == 1);
	rpipowerPropSetState(v, 4, false, true);
	CHECK(v[1] == 2);
	rpipowerPropSetState(v, 4, false, false);
	CHECK(v[0] == 4 && v[1] == 0);
}

static void
testParseState(void)
{
	uint32_t v[RPIPOWER_VAL_WORDS];
	bool on = false;

	v[0] = 2; v[1] = 1;
	CHECK(rpipowerPropParseState(v, 2, &on) == 0 && on);
	v[1] = 0;
	CHECK(rpipowerPropParseState(v, 2, &on) == 0 && !on);

	/* Device does not exist. */
	v[1] = 2;
	CHECK(rpipowerPropParseState(v, 2, &on) == ENODEV);
	v[1] = 3;
	CHECK(rpipowerPropParseState(v, 2, &on) == ENODEV);

	/* Other id, reserved bits, the sentinel left by an ignored tag. */
	v[1] = 1;
	CHECK(rpipowerPropParseState(v, 3, &on) == EPROTO);
	v[1] = 4;
	CHECK(rpipowerPropParseState(v, 2, &on) == EPROTO);
	v[1] = 0x80000001u;
	CHECK(rpipowerPropParseState(v, 2, &on) == EPROTO);
	v[1] = RPIPOWER_SENTINEL;
	CHECK(rpipowerPropParseState(v, 2, &on) == EPROTO);
}

static void
testParseTiming(void)
{
	uint32_t v[RPIPOWER_VAL_WORDS], us = 7;

	v[0] = 1; v[1] = 20000;
	CHECK(rpipowerPropParseTiming(v, 1, &us) == 0 && us == 20000);
	v[1] = 0;
	CHECK(rpipowerPropParseTiming(v, 1, &us) == 0 && us == 0);
	us = 9;
	CHECK(rpipowerPropParseTiming(v, 2, &us) == EPROTO && us == 9);
	v[1] = RPIPOWER_SENTINEL;
	CHECK(rpipowerPropParseTiming(v, 1, &us) == EPROTO && us == 9);
}

int
main(void)
{

	testBuild();
	testParseState();
	testParseTiming();
	return (CHECK_DONE("test_power_prop"));
}
