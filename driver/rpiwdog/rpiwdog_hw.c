/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Register sequences of the watchdog.  See rpiwdog_hw.h. */

#include "rpiwdog_hw.h"
#include "rpiwdog_reg.h"

#define	NS_PER_SEC	1000000000ULL

/* 2^35 ns is past the longest timer: no need to compute further. */
#define	INTERVAL_LIMIT	35

enum rpiwdogCmd
rpiwdogCmdDecode(uint32_t cmd, uint32_t *ticks)
{
	uint64_t ns, t;
	uint32_t interval;

	interval = cmd & 0xff;
	if (interval == 0)
		return (RPIWDOG_CMD_DISARM);
	if (interval >= INTERVAL_LIMIT)
		return (RPIWDOG_CMD_RANGE);

	ns = (uint64_t)1 << interval;
	t = ((ns * RPIWDOG_TICKS_PER_SEC) + NS_PER_SEC - 1) / NS_PER_SEC;
	if (t < RPIWDOG_TICKS_MIN || t > RPIWDOG_TICKS_MAX)
		return (RPIWDOG_CMD_RANGE);

	*ticks = (uint32_t)t;
	return (RPIWDOG_CMD_ARM);
}

uint32_t
rpiwdogTicksToMs(uint32_t ticks)
{

	return ((uint32_t)(((uint64_t)ticks * 1000) / RPIWDOG_TICKS_PER_SEC));
}

void
rpiwdogHwArm(volatile uint32_t *regs, uint32_t ticks)
{
	uint32_t rstc;

	regs[RPIWDOG_IDX(RPIWDOG_WDOG)] =
	    RPIWDOG_PASSWORD | (ticks & RPIWDOG_TIME_MASK);
	rstc = regs[RPIWDOG_IDX(RPIWDOG_RSTC)];
	regs[RPIWDOG_IDX(RPIWDOG_RSTC)] = RPIWDOG_PASSWORD |
	    (rstc & RPIWDOG_RSTC_WRCFG_CLR) | RPIWDOG_RSTC_FULL_RESET;
}

void
rpiwdogHwDisarm(volatile uint32_t *regs)
{

	regs[RPIWDOG_IDX(RPIWDOG_RSTC)] =
	    RPIWDOG_PASSWORD | RPIWDOG_RSTC_RESET;
}

bool
rpiwdogHwIsArmed(volatile uint32_t *regs)
{

	return ((regs[RPIWDOG_IDX(RPIWDOG_RSTC)] &
	    RPIWDOG_RSTC_FULL_RESET) != 0);
}

uint32_t
rpiwdogHwTicksLeft(volatile uint32_t *regs)
{

	return (regs[RPIWDOG_IDX(RPIWDOG_WDOG)] & RPIWDOG_TIME_MASK);
}
