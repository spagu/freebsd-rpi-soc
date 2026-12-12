/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Register sequences and arithmetic of the watchdog.  Nothing here knows
 * about the kernel or how the block was mapped, so the host tests run it
 * on a plain array (tests/test_wdog.c).  `regs` points at the start of
 * the block (RPIWDOG_BLOCK_SIZE bytes, see rpisoc_board.h).
 */

#ifndef _RPIWDOG_HW_H_
#define	_RPIWDOG_HW_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

/*
 * Shortest timer accepted: 66 ticks, 1 ms (WD_TO_1MS is the smallest
 * interval watchdog(9) names).  The longest is the 20-bit maximum,
 * 0xfffff ticks, 16.77 s at 62500 ticks/s.
 */
#define	RPIWDOG_TICKS_MIN	66
#define	RPIWDOG_TICKS_MAX	0x000fffff

/* What a watchdog(9) command asks for. */
enum rpiwdogCmd {
	RPIWDOG_CMD_DISARM,	/* interval 0: stop */
	RPIWDOG_CMD_ARM,		/* `ticks` is valid */
	RPIWDOG_CMD_RANGE,	/* outside what the hardware can do */
};

/*
 * Decode `cmd` of a watchdog(9) handler.  The low 8 bits are log2 of the
 * timeout in nanoseconds.  Ticks are rounded up, so the timer never
 * fires early.  `ticks` is written only for RPIWDOG_CMD_ARM.
 */
enum rpiwdogCmd	rpiwdogCmdDecode(uint32_t cmd, uint32_t *ticks);

/* Ticks to whole milliseconds, rounded down. */
uint32_t	rpiwdogTicksToMs(uint32_t ticks);

/* Load `ticks` (masked to 20 bits) and switch the watchdog on. */
void		rpiwdogHwArm(volatile uint32_t *regs, uint32_t ticks);

/* Stop the timer.  Touches neither the timer nor the status register. */
void		rpiwdogHwDisarm(volatile uint32_t *regs);

/* True when reset control says the timer is armed. */
bool		rpiwdogHwIsArmed(volatile uint32_t *regs);

/* Ticks left on the timer (20 bits). */
uint32_t	rpiwdogHwTicksLeft(volatile uint32_t *regs);

#endif /* _RPIWDOG_HW_H_ */
