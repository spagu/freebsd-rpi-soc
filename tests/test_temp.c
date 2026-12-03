/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpitemp/rpitemp_conv.c and rpitemp_hw.c. */

#include <stddef.h>

#include "check.h"
#include "rpitemp_conv.h"
#include "rpitemp_hw.h"

/* The temperature profiles of the three boards, as in rpisoc_board.c. */
static const struct rpisocTempProfile pi5 = {
	.base = 0x107d542000UL, .reg = 0x200, .validMask = 1u << 16,
	.codeMask = 0x3ff, .slope = -550, .offset = 450000,
};
static const struct rpisocTempProfile pi4 = {
	.reg = 0x200, .validMask = (1u << 16) | (1u << 10),
	.codeMask = 0x3ff, .slope = -487, .offset = 410040,
};
static const struct rpisocTempProfile zero2w = {
	.reg = 0x04, .validMask = 1u << 10,
	.codeMask = 0x3ff, .slope = -538, .offset = 412000,
};

static void
testCellToInt32(void)
{

	CHECK(rpitempCellToInt32(0) == 0);
	CHECK(rpitempCellToInt32(1) == 1);
	CHECK(rpitempCellToInt32(410040) == 410040);
	CHECK(rpitempCellToInt32(0x7fffffffu) == INT32_MAX);
	CHECK(rpitempCellToInt32(0xfffffe19u) == -487);
	CHECK(rpitempCellToInt32(0xffffffffu) == -1);
	CHECK(rpitempCellToInt32(0xfffffddau) == -550);
	/* INT32_MIN must not overflow on the way. */
	CHECK(rpitempCellToInt32(0x80000000u) == INT32_MIN);
}

static void
testChooseCoeff(void)
{
	struct rpitempCoeff c;
	uint32_t dt[2] = { 0xfffffe19u, 410040 };
	uint32_t zero[2] = { 0, 999 };

	/* Device tree numbers, two's complement slope. */
	CHECK(rpitempChooseCoeff(&pi4, dt, RPITEMP_COEFF_BYTES, &c) ==
	    RPITEMP_COEFF_DT);
	CHECK(c.slope == -487 && c.offset == 410040);

	dt[0] = 0xfffffdfeu;		/* -514 */
	dt[1] = 0xfffffff6u;		/* negative offset: -10 */
	CHECK(rpitempChooseCoeff(&zero2w, dt, 8, &c) == RPITEMP_COEFF_DT);
	CHECK(c.slope == -514 && c.offset == -10);

	/* Wrong length, absent property, NULL cells, zero slope. */
	CHECK(rpitempChooseCoeff(&zero2w, dt, 4, &c) == RPITEMP_COEFF_PROFILE);
	CHECK(c.slope == -538 && c.offset == 412000);
	CHECK(rpitempChooseCoeff(&pi5, dt, 12, &c) == RPITEMP_COEFF_PROFILE);
	CHECK(c.slope == -550 && c.offset == 450000);
	CHECK(rpitempChooseCoeff(&pi4, dt, -1, &c) == RPITEMP_COEFF_PROFILE);
	CHECK(c.slope == -487 && c.offset == 410040);
	CHECK(rpitempChooseCoeff(&pi4, NULL, RPITEMP_COEFF_BYTES, &c) ==
	    RPITEMP_COEFF_PROFILE);
	CHECK(c.slope == -487 && c.offset == 410040);
	CHECK(rpitempChooseCoeff(&pi4, NULL, -1, &c) == RPITEMP_COEFF_PROFILE);
	CHECK(rpitempChooseCoeff(&pi5, zero, RPITEMP_COEFF_BYTES, &c) ==
	    RPITEMP_COEFF_PROFILE);
	CHECK(c.slope == -550 && c.offset == 450000);
}

static void
testRawToMilliC(void)
{
	struct rpitempCoeff c5 = { -550, 450000 };
	struct rpitempCoeff c4 = { -487, 410040 };
	struct rpitempCoeff cz = { -538, 412000 };
	struct rpitempCoeff c;
	int32_t m;

	/* Pi 5: valid bit 16, code 700 -> 450000 - 385000. */
	m = 12345;
	CHECK(rpitempRawToMilliC(&pi5, &c5, (1u << 16) | 700, &m) ==
	    RPITEMP_OK);
	CHECK(m == 65000);
	/* Bits outside the code mask are ignored (here bit 11). */
	CHECK(rpitempRawToMilliC(&pi5, &c5, (1u << 16) | (1u << 11) | 700,
	    &m) == RPITEMP_OK);
	CHECK(m == 65000);

	/* Pi 4: either valid bit; code 700 -> 410040 - 340900. */
	CHECK(rpitempRawToMilliC(&pi4, &c4, (1u << 16) | 700, &m) ==
	    RPITEMP_OK);
	CHECK(m == 69140);
	CHECK(rpitempRawToMilliC(&pi4, &c4, (1u << 10) | 700, &m) ==
	    RPITEMP_OK);
	CHECK(m == 69140);

	/* Zero 2 W: valid bit 10 only, code 600 -> 412000 - 322800. */
	CHECK(rpitempRawToMilliC(&zero2w, &cz, (1u << 10) | 600, &m) ==
	    RPITEMP_OK);
	CHECK(m == 89200);
	CHECK(rpitempRawToMilliC(&zero2w, &cz, (1u << 16) | 600, &m) ==
	    RPITEMP_INVALID);

	/* Invalid: no write to the result. */
	m = 777;
	CHECK(rpitempRawToMilliC(&pi5, &c5, 300, &m) == RPITEMP_INVALID);
	CHECK(rpitempRawToMilliC(&pi5, &c5, 0, &m) == RPITEMP_INVALID);
	CHECK(m == 777);

	/* Implausible: code 0 gives 450000, over the maximum. */
	CHECK(rpitempRawToMilliC(&pi5, &c5, 1u << 16, &m) ==
	    RPITEMP_IMPLAUSIBLE);
	CHECK(m == 777);
	/* Code 1023 -> 450000 - 562650 = -112650, under the minimum. */
	CHECK(rpitempRawToMilliC(&pi5, &c5, (1u << 16) | 1023, &m) ==
	    RPITEMP_IMPLAUSIBLE);
	CHECK(m == 777);

	/* Inclusive upper bound: exactly 150000 is fine, one more is not. */
	c.slope = 1;
	c.offset = RPITEMP_MAX_MILLIC;
	CHECK(rpitempRawToMilliC(&pi5, &c, 1u << 16, &m) == RPITEMP_OK);
	CHECK(m == 150000);
	c.offset = RPITEMP_MAX_MILLIC + 1;
	m = 777;
	CHECK(rpitempRawToMilliC(&pi5, &c, 1u << 16, &m) ==
	    RPITEMP_IMPLAUSIBLE);
	CHECK(m == 777);

	/* Inclusive lower bound. */
	c.offset = RPITEMP_MIN_MILLIC;
	CHECK(rpitempRawToMilliC(&pi5, &c, 1u << 16, &m) == RPITEMP_OK);
	CHECK(m == -40000);
	c.offset = RPITEMP_MIN_MILLIC - 1;
	m = 777;
	CHECK(rpitempRawToMilliC(&pi5, &c, 1u << 16, &m) ==
	    RPITEMP_IMPLAUSIBLE);
	CHECK(m == 777);

	/* 64-bit arithmetic: no wrap of a 32-bit product into range. */
	c.slope = INT32_MAX;
	c.offset = 0;
	CHECK(rpitempRawToMilliC(&pi5, &c, (1u << 16) | 3, &m) ==
	    RPITEMP_IMPLAUSIBLE);
}

static void
testDeciKelvin(void)
{

	CHECK(rpitempMilliCToDeciKelvin(0) == 2732);	/* 273.15 K */
	CHECK(rpitempMilliCToDeciKelvin(25000) == 2982);
	CHECK(rpitempMilliCToDeciKelvin(100000) == 3732);
	CHECK(rpitempMilliCToDeciKelvin(-40000) == 2332);
	/* Rounding to the nearest tenth, halves up. */
	CHECK(rpitempMilliCToDeciKelvin(25049) == 2982);
	CHECK(rpitempMilliCToDeciKelvin(25050) == 2982);
	CHECK(rpitempMilliCToDeciKelvin(25099) == 2982);
	CHECK(rpitempMilliCToDeciKelvin(25100) == 2983);
	/* Clamp at 0 K. */
	CHECK(rpitempMilliCToDeciKelvin(-273150) == 0);
	CHECK(rpitempMilliCToDeciKelvin(-273101) == 0);
	CHECK(rpitempMilliCToDeciKelvin(-273100) == 1);
	CHECK(rpitempMilliCToDeciKelvin(-273151) == 0);
	CHECK(rpitempMilliCToDeciKelvin(INT32_MIN) == 0);
	CHECK(rpitempMilliCToDeciKelvin(INT32_MAX) == 21477568);
}

static void
testHwRead(void)
{
	volatile uint32_t regs[0x100 / sizeof(uint32_t)];
	size_t i;

	for (i = 0; i < sizeof(regs) / sizeof(regs[0]); i++)
		regs[i] = 0xa5000000u + (uint32_t)i;
	CHECK(rpitempHwRead(regs, 0) == 0xa5000000u);
	CHECK(rpitempHwRead(regs, 0x04) == 0xa5000001u);
	CHECK(rpitempHwRead(regs, 0x80) == 0xa5000020u);
	CHECK(rpitempHwRead(regs, 0xfc) == 0xa500003fu);
}

int
main(void)
{

	testCellToInt32();
	testChooseCoeff();
	testRawToMilliC();
	testDeciKelvin();
	testHwRead();
	return (CHECK_DONE("test_temp"));
}
