/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/wdograte_fit.c. */

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "check.h"
#include "wdograte_fit.h"

static int
near(double a, double b, double eps)
{

	return (fabs(a - b) <= eps);
}

static void
testParse(void)
{
	struct wdogRateSample s;

	CHECK(wdogRateParse("15740 123456789", &s) == 0);
	CHECK(s.ticks == 15740 && s.ns == 123456789);
	CHECK(wdogRateParse(" 1\t2 \n", &s) == 0);
	CHECK(s.ticks == 1 && s.ns == 2);
	CHECK(wdogRateParse("4294967295 0", &s) == 0 && s.ticks == UINT32_MAX);
	CHECK(wdogRateParse("4294967296 0", &s) == EINVAL);
	CHECK(wdogRateParse("", &s) == EINVAL);
	CHECK(wdogRateParse("12", &s) == EINVAL);
	CHECK(wdogRateParse("12 x", &s) == EINVAL);
	CHECK(wdogRateParse("-1 5", &s) == EINVAL);
	CHECK(wdogRateParse("1 2 3", &s) == EINVAL);
	CHECK(wdogRateParse("99999999999999999999999 1", &s) == EINVAL);
}

static void
testFitExact(void)
{
	struct wdogRateSample s[5];
	struct wdogRateResult r;
	int i;

	/* 65536 ticks/s sampled every 0.25 s: 16384 ticks per step. */
	for (i = 0; i < 5; i++) {
		s[i].ticks = 100000 - (uint32_t)i * 16384;
		s[i].ns = 5000000000ull + (uint64_t)i * 250000000ull;
	}
	wdogRateFit(s, 5, &r);
	CHECK(r.status == WDOGRATE_OK);
	CHECK(near(r.rate, 65536.0, 1e-6));
	CHECK(near(r.ratio, 1.0, 1e-9));
	CHECK(near(r.residual, 0.0, 1e-6));
	CHECK(strcmp(wdogRateStatusName(r.status), "counting down") == 0);
}

static void
testFitNoisy(void)
{
	struct wdogRateSample s[4] = {
		{ 100000, 0 }, { 84000, 250000000 },
		{ 67000, 500000000 }, { 51000, 750000000 },
	};
	struct wdogRateResult r;

	wdogRateFit(s, 4, &r);
	CHECK(r.status == WDOGRATE_OK);
	CHECK(r.rate > 64000 && r.rate < 66000);
	CHECK(r.residual > 0 && r.residual < 1000);
	CHECK(near(r.ratio, r.rate / 65536.0, 1e-12));
}

static void
testFlags(void)
{
	struct wdogRateSample few[1] = { { 5, 1 } };
	struct wdogRateSample back[2] = { { 9, 10 }, { 8, 5 } };
	struct wdogRateSample same[2] = { { 9, 10 }, { 8, 10 } };
	struct wdogRateSample frozen[3] = { { 7, 1 }, { 7, 2 }, { 7, 3 } };
	struct wdogRateSample rise[3] = { { 7, 1 }, { 9, 2 }, { 8, 3 } };
	struct wdogRateSample wrap[3] = { { 7, 1 }, { 5, 2 }, { 1000000, 3 } };
	struct wdogRateResult r;

	wdogRateFit(few, 1, &r);
	CHECK(r.status == WDOGRATE_FEW && r.rate == 0);
	wdogRateFit(few, 0, &r);
	CHECK(r.status == WDOGRATE_FEW);
	wdogRateFit(back, 2, &r);
	CHECK(r.status == WDOGRATE_NOTIME);
	wdogRateFit(same, 2, &r);
	CHECK(r.status == WDOGRATE_NOTIME);
	wdogRateFit(frozen, 3, &r);
	CHECK(r.status == WDOGRATE_FROZEN && r.rate == 0 && r.ratio == 0);
	wdogRateFit(rise, 3, &r);
	CHECK(r.status == WDOGRATE_REARM);
	wdogRateFit(wrap, 3, &r);
	CHECK(r.status == WDOGRATE_REARM);
}

static void
testNames(void)
{
	CHECK(strstr(wdogRateStatusName(WDOGRATE_FEW), "few") != NULL);
	CHECK(strstr(wdogRateStatusName(WDOGRATE_NOTIME), "time") != NULL);
	CHECK(strstr(wdogRateStatusName(WDOGRATE_FROZEN), "frozen") != NULL);
	CHECK(strstr(wdogRateStatusName(WDOGRATE_REARM), "rising") != NULL);
	CHECK(strcmp(wdogRateStatusName((enum wdogRateStatus)99),
	    "unknown") == 0);
}

int
main(void)
{

	testParse();
	testFitExact();
	testFitNoisy();
	testFlags();
	testNames();
	return (CHECK_DONE("test_wdograte"));
}
