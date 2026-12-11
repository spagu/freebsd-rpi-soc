/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpipmic/rpipmic_conv.c. */

#include <stddef.h>

#include "check.h"
#include "rpipmic_conv.h"

/* Only the three read registers have a cache slot; nothing else is sent. */
static void
testRegIndex(void)
{
	int reg, allowed = 0;

	CHECK(rpipmicRegIndex(RPIPMIC_REG_TEMP) == 0);
	CHECK(rpipmicRegIndex(RPIPMIC_REG_AN0) == 1);
	CHECK(rpipmicRegIndex(RPIPMIC_REG_AN1) == 2);
	CHECK(RPIPMIC_REG_TEMP == 0x1b && RPIPMIC_REG_AN0 == 0x1c &&
	    RPIPMIC_REG_AN1 == 0x1d);
	for (reg = 0; reg < 256; reg++)
		if (rpipmicRegIndex((uint8_t)reg) >= 0)
			allowed++;
	CHECK(allowed == RPIPMIC_NREGS && allowed == 3);
	CHECK(rpipmicRegIndex(0x1a) < 0 && rpipmicRegIndex(0x1e) < 0);
	CHECK(rpipmicRegIndex(0x00) < 0 && rpipmicRegIndex(0xff) < 0);
}

/* The profile's address, a tunable that overrides it, and refusals. */
static void
testAddrChoose(void)
{

	CHECK(rpipmicAddrChoose(0x2d, 0) == 0x2d);	/* tunable unset */
	CHECK(rpipmicAddrChoose(0x2d, -1) == 0x2d);
	CHECK(rpipmicAddrChoose(0x2d, 0x30) == 0x30);
	CHECK(rpipmicAddrChoose(0, 0x30) == 0x30);	/* no profile address */
	CHECK(rpipmicAddrChoose(0, 0) == 0);		/* nothing to use */
	CHECK(rpipmicAddrChoose(0x2d, 0x08) == 0x08);	/* edges of the range */
	CHECK(rpipmicAddrChoose(0x2d, 0x77) == 0x77);
	CHECK(rpipmicAddrChoose(0x2d, 0x07) == 0);	/* reserved */
	CHECK(rpipmicAddrChoose(0x2d, 0x78) == 0);	/* reserved */
	CHECK(rpipmicAddrChoose(0x2d, 0x100) == 0);	/* not 7 bits */
	CHECK(rpipmicAddrChoose(0x2d, -5) == 0x2d);
	CHECK(rpipmicAddrChoose(0x7f, 0) == 0);		/* profile out of range */
	CHECK(rpipmicAddrChoose(0x05, 0) == 0);
	CHECK(RPIPMIC_BUS_ADDR(0x2d) == 0x5a);
}

static void
testBusMatch(void)
{

	CHECK(rpipmicBusMatch(-1, 0) && rpipmicBusMatch(-1, 7));
	CHECK(rpipmicBusMatch(0, 0) && !rpipmicBusMatch(0, 1));
	CHECK(rpipmicBusMatch(2, 2) && !rpipmicBusMatch(2, 0));
}

/* DEC = (T - 25) * 1.06 + 95 and its inverse, with the plausible range. */
static void
testCodeToMilliC(void)
{
	int32_t t = 12345;
	int code;

	/* DEC 95 is 25 C, by the formula. */
	CHECK(rpipmicCodeToMilliC(95, &t) == RPIPMIC_OK && t == 25000);
	/* 11 codes above: 11 / 1.06 = 10.377 C. */
	CHECK(rpipmicCodeToMilliC(106, &t) == RPIPMIC_OK && t == 35377);
	/* Below 25 C: -10 / 1.06 = -9.434 C, rounded away from zero. */
	CHECK(rpipmicCodeToMilliC(85, &t) == RPIPMIC_OK && t == 15566);
	CHECK(rpipmicCodeToMilliC(100, &t) == RPIPMIC_OK && t == 29717);

	/* Range edges: -40 C is code 26.1, 150 C is code 227.5. */
	t = 777;
	CHECK(rpipmicCodeToMilliC(26, &t) == RPIPMIC_IMPLAUSIBLE && t == 777);
	CHECK(rpipmicCodeToMilliC(27, &t) == RPIPMIC_OK && t == -39151);
	CHECK(rpipmicCodeToMilliC(227, &t) == RPIPMIC_OK && t == 149528);
	t = 777;
	CHECK(rpipmicCodeToMilliC(228, &t) == RPIPMIC_IMPLAUSIBLE && t == 777);

	/* A bus that reads all zeros or all ones is not a temperature. */
	CHECK(rpipmicCodeToMilliC(0x00, &t) == RPIPMIC_IMPLAUSIBLE);
	CHECK(rpipmicCodeToMilliC(0xff, &t) == RPIPMIC_IMPLAUSIBLE);
	CHECK(t == 777);

	/* Forward, then the datasheet formula back: within 0.01 of a code. */
	for (code = 27; code <= 227; code++) {
		double back;

		CHECK(rpipmicCodeToMilliC((uint8_t)code, &t) == RPIPMIC_OK);
		back = ((double)t / 1000.0 - 25.0) * 1.06 + 95.0;
		CHECK(back > code - 0.01 && back < code + 0.01);
	}
}

static void
testDeciKelvin(void)
{

	CHECK(rpipmicMilliCToDeciKelvin(0) == 2732);	/* 273.15 K, half up */
	CHECK(rpipmicMilliCToDeciKelvin(25000) == 2982);
	CHECK(rpipmicMilliCToDeciKelvin(-39151) == 2340);
	CHECK(rpipmicMilliCToDeciKelvin(149528) == 4227);
	CHECK(rpipmicMilliCToDeciKelvin(-273150) == 0);
	CHECK(rpipmicMilliCToDeciKelvin(-300000) == 0);	/* below 0 K: 0 */
}

/* A reading is reused for the interval; a clock that went back is not. */
static void
testCacheFresh(void)
{
	const int64_t iv = 1000;

	CHECK(!rpipmicCacheFresh(false, 5000, 5000, iv));	/* never read */
	CHECK(rpipmicCacheFresh(true, 5000, 5000, iv));
	CHECK(rpipmicCacheFresh(true, 5999, 5000, iv));
	CHECK(!rpipmicCacheFresh(true, 6000, 5000, iv));	/* due */
	CHECK(!rpipmicCacheFresh(true, 9000, 5000, iv));
	CHECK(!rpipmicCacheFresh(true, 4999, 5000, iv));	/* went back */
}

int
main(void)
{

	testRegIndex();
	testAddrChoose();
	testBusMatch();
	testCodeToMilliC();
	testDeciKelvin();
	testCacheFresh();
	return (CHECK_DONE("test_pmic"));
}
