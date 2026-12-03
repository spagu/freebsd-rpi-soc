/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of the power management block's watchdog.  Offsets are
 * from the start of the block (wdogBase in the board profile).
 *
 * [R] bcm2835_wdt.c (rpi-6.12.y): PM_RSTC 0x1c, PM_RSTS 0x20,
 *     PM_WDOG 0x24, password 0x5a000000, timer mask 0x000fffff in
 *     1/65536 s, WRCFG clear 0xffffffcf, full reset 0x20, stop 0x102.
 * [R] bcm2835-pm.c hands the watchdog child the block's base (reg-name
 *     "pm") for brcm,bcm2835-pm and brcm,bcm2712-pm alike, and
 *     bcm2835_wdt.c has no per-SoC branch: the layout is the same.
 * [R] FreeBSD bcm2835_wdog.c reads the same registers at 0x00/0x04/0x08
 *     from a base 0x1c higher (UPSTREAM_DTB_REGS_OFFSET): offset 0x1c
 *     of the block, as here.
 */

#ifndef _RPIWDOG_REG_H_
#define	_RPIWDOG_REG_H_

#define	RPIWDOG_RSTC		0x1c	/* reset control */
#define	RPIWDOG_RSTS		0x20	/* reset status, boot partition: not ours */
#define	RPIWDOG_WDOG		0x24	/* timer */

#define	RPIWDOG_PASSWORD	0x5a000000
#define	RPIWDOG_TIME_MASK	0x000fffff
#define	RPIWDOG_RSTC_WRCFG_CLR	0xffffffcf
#define	RPIWDOG_RSTC_FULL_RESET	0x00000020
#define	RPIWDOG_RSTC_RESET	0x00000102	/* value that stops the timer */

#define	RPIWDOG_TICKS_PER_SEC	65536

/* Register index in a uint32_t array. */
#define	RPIWDOG_IDX(reg)	((reg) / sizeof(uint32_t))

#endif /* _RPIWDOG_REG_H_ */
