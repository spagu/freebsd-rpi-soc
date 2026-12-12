/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for tools/gpiocount_calc.c. */

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "check.h"
#include "gpiocount_calc.h"

#define	SEC	4294967296LL		/* one second in sbintime_t */
#define	COUNT(a)	(sizeof(a) / sizeof((a)[0]))

static int
near(double a, double b, double eps)
{

	return (fabs(a - b) <= eps);
}

/* A square wave: `cycles` periods of `period` ticks, high for `high` of them. */
static size_t
square(struct gpioCountEvent *ev, size_t cycles, int64_t start,
    int64_t period, int64_t high, bool both)
{
	size_t i, n = 0;

	for (i = 0; i < cycles; i++) {
		ev[n].time = start + (int64_t)i * period;
		ev[n++].state = true;
		if (both) {
			ev[n].time = start + (int64_t)i * period + high;
			ev[n++].state = false;
		}
	}
	return (n);
}

static void
testRisingFrequency(void)
{
	struct gpioCountEvent ev[2001];
	struct gpioCountResult r;
	size_t n;

	/* 1 kHz: 2001 rising edges 1/1000 s apart, 2 s from first to last. */
	n = square(ev, 2001, 7 * SEC, SEC / 1000, 0, false);
	gpioCountCompute(ev, n, false, false, &r);
	CHECK(r.status == GPIOCOUNT_OK);
	CHECK(r.events == 2001 && r.rising == 2001 && r.falling == 0);
	CHECK(r.haveFreq && near(r.freqHz, 1000.0, 0.01));
	CHECK(near(r.spanSec, 2.0, 1e-6));
	CHECK(r.high.n == 0 && r.duty.n == 0);
	CHECK(strcmp(gpioCountStatusName(r.status), "ok") == 0);
}

static void
testBothEdgesDuty(void)
{
	struct gpioCountEvent ev[400];
	struct gpioCountResult r;
	size_t n;

	/* 1 kHz, 25 % high. */
	n = square(ev, 200, SEC, SEC / 1000, SEC / 4000, true);
	gpioCountCompute(ev, n, true, false, &r);
	CHECK(r.status == GPIOCOUNT_OK);
	CHECK(r.rising == 200 && r.falling == 200 && r.dropped == 0);
	CHECK(near(r.freqHz, 1000.0, 0.01));
	CHECK(near(r.high.mean, 0.00025, 1e-8));
	CHECK(near(r.low.mean, 0.00075, 1e-8));
	CHECK(r.high.n == 200 && r.low.n == 199);
	CHECK(near(r.duty.mean, 25.0, 1e-4));
	CHECK(near(r.duty.min, 25.0, 1e-4) && near(r.duty.max, 25.0, 1e-4));
}

static void
testMinMaxVary(void)
{
	/* Two cycles: 10 of 40 ticks and 30 of 40 ticks, a third rising ends them. */
	struct gpioCountEvent ev[] = {
		{ 0, true }, { 10, false }, { 40, true }, { 70, false },
		{ 80, true },
	};
	struct gpioCountResult r;

	gpioCountCompute(ev, COUNT(ev), true, false, &r);
	CHECK(r.status == GPIOCOUNT_OK);
	CHECK(r.duty.n == 2);
	CHECK(near(r.duty.min, 25.0, 1e-9) && near(r.duty.max, 75.0, 1e-9));
	CHECK(near(r.duty.mean, 50.0, 1e-9));
	CHECK(near(r.high.min, 10 / GPIOCOUNT_SBT_PER_SEC, 1e-15));
	CHECK(near(r.high.max, 30 / GPIOCOUNT_SBT_PER_SEC, 1e-15));
	CHECK(near(r.low.min, 10 / GPIOCOUNT_SBT_PER_SEC, 1e-15));
	CHECK(near(r.low.max, 30 / GPIOCOUNT_SBT_PER_SEC, 1e-15));
}

static void
testNoEdgesAndOneEdge(void)
{
	struct gpioCountEvent one[] = { { SEC, true } };
	struct gpioCountEvent fall[] = { { SEC, false } };
	struct gpioCountEvent pair[] = { { SEC, true }, { 2 * SEC, false } };
	struct gpioCountResult r;

	gpioCountCompute(one, 0, false, false, &r);
	CHECK(r.status == GPIOCOUNT_NOEDGES && !r.haveFreq && r.events == 0);
	CHECK(strcmp(gpioCountStatusName(r.status), "noEdges") == 0);
	gpioCountCompute(one, 1, false, false, &r);
	CHECK(r.status == GPIOCOUNT_ONEEDGE && !r.haveFreq && r.rising == 1);
	CHECK(strcmp(gpioCountStatusName(r.status), "oneEdge") == 0);
	gpioCountCompute(fall, 1, true, false, &r);
	CHECK(r.status == GPIOCOUNT_ONEEDGE && r.falling == 1 && r.rising == 0);
	gpioCountCompute(pair, 2, true, false, &r);
	CHECK(r.status == GPIOCOUNT_ONEEDGE && r.high.n == 1);
	CHECK(r.duty.n == 0);
}

static void
testDutyNeedsAFullCycle(void)
{
	struct gpioCountEvent lostRise[] = {
		{ 0, true }, { 5, false }, { 9, false },
	};
	struct gpioCountEvent zeroPeriod[] = {
		{ 5, true }, { 5, false }, { 5, true },
	};
	struct gpioCountResult r;

	gpioCountCompute(lostRise, 3, true, false, &r);
	CHECK(r.duty.n == 0 && r.dropped == 1);
	gpioCountCompute(zeroPeriod, 3, true, false, &r);
	CHECK(r.duty.n == 0 && r.dropped == 0 && r.status == GPIOCOUNT_NOTIME);
}

static void
testNoTime(void)
{
	struct gpioCountEvent ev[] = { { SEC, true }, { SEC, true } };
	struct gpioCountResult r;

	gpioCountCompute(ev, 2, false, false, &r);
	CHECK(r.status == GPIOCOUNT_NOTIME && !r.haveFreq && r.spanSec == 0);
	CHECK(strcmp(gpioCountStatusName(r.status), "noTime") == 0);
}

static void
testUnordered(void)
{
	struct gpioCountEvent ev[] = {
		{ 3 * SEC, true }, { 2 * SEC, true }, { 4 * SEC, true },
	};
	struct gpioCountResult r;

	gpioCountCompute(ev, 3, false, false, &r);
	CHECK(r.status == GPIOCOUNT_UNORDERED && !r.haveFreq);
	CHECK(r.events == 3);
	CHECK(strcmp(gpioCountStatusName(r.status), "unordered") == 0);
}

static void
testLargeTimes(void)
{
	/* Times near the top of int64_t: the span must not overflow. */
	struct gpioCountEvent ev[] = {
		{ INT64_MAX - 3 * SEC, true }, { INT64_MAX - 2 * SEC, true },
		{ INT64_MAX - SEC, true },
	};
	struct gpioCountResult r;

	gpioCountCompute(ev, 3, false, false, &r);
	CHECK(r.status == GPIOCOUNT_OK && near(r.freqHz, 1.0, 1e-9));
	/* Across zero: the sign of the timestamps does not matter. */
	ev[0].time = -SEC;
	ev[1].time = 0;
	ev[2].time = SEC;
	gpioCountCompute(ev, 3, false, false, &r);
	CHECK(r.status == GPIOCOUNT_OK && near(r.freqHz, 1.0, 1e-9));
}

static void
testOverrun(void)
{
	struct gpioCountEvent ev[100];
	struct gpioCountResult r;
	size_t n;

	/* The caller saw the fifo full: figures are filled, status says void. */
	n = square(ev, 100, SEC, SEC / 1000, 0, false);
	gpioCountCompute(ev, n, false, true, &r);
	CHECK(r.status == GPIOCOUNT_OVERRUN && r.overrun && r.haveFreq);
	CHECK(strcmp(gpioCountStatusName(r.status), "overrun") == 0);

	/* A lost falling edge: two rising in a row with both edges reported. */
	n = square(ev, 10, SEC, SEC / 1000, SEC / 4000, true);
	memmove(&ev[3], &ev[4], (n - 4) * sizeof(ev[0]));
	n -= 1;
	gpioCountCompute(ev, n, true, false, &r);
	CHECK(r.status == GPIOCOUNT_OVERRUN && r.dropped == 1 && !r.overrun);

	/* The same shape without `both` is not a loss: rising edges only. */
	n = square(ev, 10, SEC, SEC / 1000, 0, false);
	gpioCountCompute(ev, n, false, false, &r);
	CHECK(r.status == GPIOCOUNT_OK && r.dropped == 0);
}

static void
testFormat(void)
{
	struct gpioCountEvent ev[400];
	struct gpioCountResult r;
	char buf[512], small[16];
	size_t n;

	n = square(ev, 200, SEC, SEC / 1000, SEC / 2000, true);
	gpioCountCompute(ev, n, true, false, &r);
	CHECK(gpioCountFormat(buf, sizeof(buf), 17, GPIOCOUNT_BOTH, &r) > 0);
	CHECK(strstr(buf, "gpiocount pin=17 edge=both status=ok events=400 "
	    "rising=200 falling=200 spanS=0.199000 freqHz=1000.000 "
	    "dropped=0") == buf);
	CHECK(strstr(buf, " highMeanUs=500.000 highMinUs=500.000 "
	    "highMaxUs=500.000") != NULL);
	CHECK(strstr(buf, " lowMeanUs=500.000") != NULL);
	CHECK(strstr(buf, " dutyMeanPct=50.000 dutyMinPct=50.000 "
	    "dutyMaxPct=50.000") != NULL);

	/* Rising only: no timing keys; no frequency: freqHz=na. */
	n = square(ev, 1, SEC, SEC / 1000, 0, false);
	gpioCountCompute(ev, n, false, false, &r);
	gpioCountFormat(buf, sizeof(buf), 4, GPIOCOUNT_RISING, &r);
	CHECK(strstr(buf, "edge=rising status=oneEdge") != NULL);
	CHECK(strstr(buf, "freqHz=na") != NULL);
	CHECK(strstr(buf, "high") == NULL && strstr(buf, "duty") == NULL);

	/* Both edges without a full cycle: the keys are there with na. */
	gpioCountCompute(ev, 0, true, false, &r);
	gpioCountFormat(buf, sizeof(buf), 4, GPIOCOUNT_BOTH, &r);
	CHECK(strstr(buf, " highMeanUs=na highMinUs=na highMaxUs=na") != NULL);
	CHECK(strstr(buf, " dutyMaxPct=na") != NULL);

	/* A short buffer is cut, not overrun, and the length is the full one. */
	CHECK(gpioCountFormat(small, sizeof(small), 4, GPIOCOUNT_BOTH, &r) >
	    (int)sizeof(small));
	CHECK(strlen(small) == sizeof(small) - 1);
}

static void
testStatusNameUnknown(void)
{

	CHECK(strcmp(gpioCountStatusName((enum gpioCountStatus)99),
	    "unknown") == 0);
}

static void
testParse(void)
{
	enum gpioCountEdge e = GPIOCOUNT_BOTH;
	unsigned long v = 0;

	CHECK(gpioCountParseEdge("rising", &e) == 0 && e == GPIOCOUNT_RISING);
	CHECK(gpioCountParseEdge("both", &e) == 0 && e == GPIOCOUNT_BOTH);
	CHECK(gpioCountParseEdge("falling", &e) == EINVAL);
	CHECK(gpioCountParseEdge("", &e) == EINVAL);

	CHECK(gpioCountParseUint("3", 1, 3600, &v) == 0 && v == 3);
	CHECK(gpioCountParseUint("3600", 1, 3600, &v) == 0 && v == 3600);
	CHECK(gpioCountParseUint("0", 0, 10, &v) == 0 && v == 0);
	CHECK(gpioCountParseUint("0", 1, 3600, &v) == EINVAL);
	CHECK(gpioCountParseUint("3601", 1, 3600, &v) == EINVAL);
	CHECK(gpioCountParseUint("", 0, 10, &v) == EINVAL);
	CHECK(gpioCountParseUint("-1", 0, 10, &v) == EINVAL);
	CHECK(gpioCountParseUint("+1", 0, 10, &v) == EINVAL);
	CHECK(gpioCountParseUint(" 1", 0, 10, &v) == EINVAL);
	CHECK(gpioCountParseUint("1x", 0, 10, &v) == EINVAL);
	CHECK(gpioCountParseUint("x1", 0, 10, &v) == EINVAL);
	CHECK(gpioCountParseUint("99999999999999999999999", 0, 10, &v) ==
	    EINVAL);
}

static void
testPinCheck(void)
{
	struct gpioCountPinInfo p = { true, false, false, true };

	CHECK(gpioCountPinCheck(&p, false) == GPIOCOUNT_PIN_OK);
	CHECK(gpioCountPinCheck(&p, true) == GPIOCOUNT_PIN_OK);
	p.edgeCapable = false;
	CHECK(gpioCountPinCheck(&p, true) == GPIOCOUNT_PIN_NOEDGE);
	p.edgeCapable = true;
	p.intrAttached = true;
	CHECK(gpioCountPinCheck(&p, true) == GPIOCOUNT_PIN_BUSY);
	p.intrAttached = false;
	p.input = false;
	CHECK(gpioCountPinCheck(&p, true) == GPIOCOUNT_PIN_ALT);
	p.output = true;
	CHECK(gpioCountPinCheck(&p, false) == GPIOCOUNT_PIN_NOTINPUT);
	CHECK(gpioCountPinCheck(&p, true) == GPIOCOUNT_PIN_OK);
}

static void
testVerdictText(void)
{
	int v;

	for (v = GPIOCOUNT_PIN_OK; v <= GPIOCOUNT_PIN_NOTINPUT; v++)
		CHECK(strlen(gpioCountVerdictText((enum gpioCountVerdict)v)) >
		    20);
	CHECK(strstr(gpioCountVerdictText(GPIOCOUNT_PIN_NOTINPUT), "-F") !=
	    NULL);
	CHECK(strcmp(gpioCountVerdictText((enum gpioCountVerdict)99),
	    "unknown") == 0);
}

int
main(void)
{

	testRisingFrequency();
	testBothEdgesDuty();
	testMinMaxVary();
	testNoEdgesAndOneEdge();
	testDutyNeedsAFullCycle();
	testNoTime();
	testUnordered();
	testLargeTimes();
	testOverrun();
	testFormat();
	testStatusNameUnknown();
	testParse();
	testPinCheck();
	testVerdictText();
	return (CHECK_DONE("test_gpiocount"));
}
