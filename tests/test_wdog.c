/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Host tests for driver/rpiwdog/rpiwdog_hw.c. */

#include <stdbool.h>
#include <stdint.h>

#include "check.h"
#include "rpiwdog_hw.h"
#include "rpiwdog_reg.h"

#define	SENTINEL	0xdeadbeefu
#define	TICKS_SET	0xa5a5a5a5u

/* The register block as a plain array, large enough for WDOG. */
static uint32_t regs[RPIWDOG_IDX(RPIWDOG_WDOG) + 1];

static void
fillRegs(uint32_t rstc, uint32_t rsts, uint32_t wdog)
{

	regs[RPIWDOG_IDX(RPIWDOG_RSTC)] = rstc;
	regs[RPIWDOG_IDX(RPIWDOG_RSTS)] = rsts;
	regs[RPIWDOG_IDX(RPIWDOG_WDOG)] = wdog;
}

static void
testDecode(void)
{
	uint32_t ticks, interval;

	/* Disarm: interval 0, whatever the high bits say. */
	ticks = TICKS_SET;
	CHECK(rpiwdogCmdDecode(0, &ticks) == RPIWDOG_CMD_DISARM);
	CHECK(rpiwdogCmdDecode(0xffffff00, &ticks) == RPIWDOG_CMD_DISARM);
	CHECK(ticks == TICKS_SET);

	/* Every interval 0..40: ranges and exact ticks. */
	for (interval = 0; interval <= 40; interval++) {
		ticks = TICKS_SET;
		if (interval == 0) {
			CHECK(rpiwdogCmdDecode(interval, &ticks) ==
			    RPIWDOG_CMD_DISARM);
			CHECK(ticks == TICKS_SET);
		} else if (interval < 20 || interval > 33) {
			/* Below 1 ms (2^20 ns), or 2^34 ns (17.18 s) and up,
			 * past the 16.77 s the 20-bit register holds. */
			CHECK(rpiwdogCmdDecode(interval, &ticks) ==
			    RPIWDOG_CMD_RANGE);
			CHECK(ticks == TICKS_SET);
		} else {
			CHECK(rpiwdogCmdDecode(interval, &ticks) ==
			    RPIWDOG_CMD_ARM);
			CHECK(ticks >= RPIWDOG_TICKS_MIN &&
			    ticks <= RPIWDOG_TICKS_MAX);
		}
	}

	/* Exact values, rounded up. */
	CHECK(rpiwdogCmdDecode(20, &ticks) == RPIWDOG_CMD_ARM && ticks == 66);
	CHECK(rpiwdogCmdDecode(30, &ticks) == RPIWDOG_CMD_ARM &&
	    ticks == 67109);
	CHECK(rpiwdogCmdDecode(33, &ticks) == RPIWDOG_CMD_ARM &&
	    ticks == 536871);

	/* Bits above the low 8 are ignored. */
	ticks = 0;
	CHECK(rpiwdogCmdDecode(0xabcdee00 | 30, &ticks) == RPIWDOG_CMD_ARM &&
	    ticks == 67109);
	CHECK(rpiwdogCmdDecode(0x100, &ticks) == RPIWDOG_CMD_DISARM);
}

static void
testTicksToMs(void)
{

	CHECK(rpiwdogTicksToMs(0) == 0);
	CHECK(rpiwdogTicksToMs(66) == 1);
	CHECK(rpiwdogTicksToMs(RPIWDOG_TICKS_PER_SEC) == 1000);
	CHECK(rpiwdogTicksToMs(RPIWDOG_TICKS_MAX) == 16777);
	/* No 32-bit overflow in ticks * 1000. */
	CHECK(rpiwdogTicksToMs(0xffffffffu) == 68719476);
}

static void
testArm(void)
{

	/* Other RSTC bits are kept, the WRCFG field is replaced. */
	fillRegs(0x00000ff3, SENTINEL, 0);
	rpiwdogHwArm(regs, 67109);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_WDOG)] == (0x5a000000u | 67109));
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTC)] ==
	    (0x5a000000u | (0x00000ff3u & 0xffffffcfu) | 0x20u));
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTS)] == SENTINEL);

	/* Old WRCFG bits do not leak through. */
	fillRegs(0x00ffffffu, SENTINEL, 0);
	rpiwdogHwArm(regs, 1);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTC)] == 0x5affffefu);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTS)] == SENTINEL);

	/* Ticks are masked to 20 bits. */
	fillRegs(0, SENTINEL, 0);
	rpiwdogHwArm(regs, 0xfff12345u);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_WDOG)] == 0x5a012345u);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTC)] == 0x5a000020u);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTS)] == SENTINEL);
}

static void
testDisarm(void)
{

	fillRegs(0x00000020, SENTINEL, 0x5a001234);
	rpiwdogHwDisarm(regs);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTC)] == 0x5a000102u);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_WDOG)] == 0x5a001234u);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTS)] == SENTINEL);
}

static void
testState(void)
{

	fillRegs(0x20, SENTINEL, 0);
	CHECK(rpiwdogHwIsArmed(regs));
	fillRegs(0x5a000020, SENTINEL, 0);
	CHECK(rpiwdogHwIsArmed(regs));
	fillRegs(0x5a000102, SENTINEL, 0);
	CHECK(!rpiwdogHwIsArmed(regs));
	fillRegs(0, SENTINEL, 0);
	CHECK(!rpiwdogHwIsArmed(regs));

	/* Ticks left: low 20 bits only. */
	fillRegs(0, SENTINEL, 0x5a0abcde);
	CHECK(rpiwdogHwTicksLeft(regs) == 0xabcde);
	fillRegs(0, SENTINEL, 0);
	CHECK(rpiwdogHwTicksLeft(regs) == 0);
	CHECK(regs[RPIWDOG_IDX(RPIWDOG_RSTS)] == SENTINEL);
}

int
main(void)
{

	testDecode();
	testTicksToMs();
	testArm();
	testDisarm();
	testState();
	return (CHECK_DONE("test_wdog"));
}
