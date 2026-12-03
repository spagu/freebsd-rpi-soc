/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpifreq/rpifreq_levels.c. */

#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "rpifreq_levels.h"

int
main(void)
{
	uint32_t out[RPIFREQ_MAX_LEVELS];
	uint32_t i;
	size_t n;

	/* Pi 5: 1500..2400 step 100, ten levels, descending. */
	n = rpifreqLevels(1500, 2400, 100, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 10);
	for (i = 0; i < 10; i++)
		CHECK(out[i] == 2400 - 100 * i);
	CHECK(out[0] == 2400 && out[9] == 1500);

	/* Exactly cap levels still fit. */
	n = rpifreqLevels(1500, 2400, 100, out, 10);
	CHECK(n == 10);

	/* Step does not divide the range: min is still last. */
	n = rpifreqLevels(1000, 2400, 300, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 6);
	CHECK(out[0] == 2400 && out[1] == 2100 && out[2] == 1800 &&
	    out[3] == 1500 && out[4] == 1200 && out[5] == 1000);

	/* Step larger than the range: max, then min. */
	n = rpifreqLevels(1000, 1500, 2000, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 2 && out[0] == 1500 && out[1] == 1000);

	/* min == max: one level. */
	n = rpifreqLevels(1800, 1800, 100, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 1 && out[0] == 1800);

	/* Rejections. */
	n = rpifreqLevels(0, 2400, 100, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 0);
	n = rpifreqLevels(2500, 2400, 100, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 0);
	n = rpifreqLevels(1500, 2400, 0, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 0);
	n = rpifreqLevels(1500, 2400, 100, NULL, RPIFREQ_MAX_LEVELS);
	CHECK(n == 0);

	/* Cap too small: nothing written. */
	out[0] = 0xdeadbeef;
	n = rpifreqLevels(1500, 2400, 100, out, 9);
	CHECK(n == 0 && out[0] == 0xdeadbeef);
	n = rpifreqLevels(1500, 2400, 100, out, 0);
	CHECK(n == 0);

	/* The count is 64-bit: a huge range is rejected, not wrapped. */
	n = rpifreqLevels(1, UINT32_MAX, 1, out, RPIFREQ_MAX_LEVELS);
	CHECK(n == 0);

	/* Hz to MHz rounds to nearest. */
	CHECK(rpifreqHzToMhz(0) == 0);
	CHECK(rpifreqHzToMhz(499999) == 0);
	CHECK(rpifreqHzToMhz(500000) == 1);
	CHECK(rpifreqHzToMhz(1500000000u) == 1500);
	CHECK(rpifreqHzToMhz(2399999999u) == 2400);
	CHECK(rpifreqHzToMhz(UINT32_MAX) == 4295);

	/* MHz to Hz, 0 on overflow. */
	CHECK(rpifreqMhzToHz(0) == 0);
	CHECK(rpifreqMhzToHz(2400) == 2400000000u);
	CHECK(rpifreqMhzToHz(4294) == 4294000000u);
	CHECK(rpifreqMhzToHz(4295) == 0);
	CHECK(rpifreqMhzToHz(UINT32_MAX) == 0);

	return (CHECK_DONE("test_freq_levels"));
}
