/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Registers of the power management block's watchdog.  Offsets are
 * from the start of the block (wdogBase in the board profile).
 *
 * [R] FreeBSD bcm2835_wdog.c: RSTC, RSTS and WDOG at 0x00, 0x04, 0x08
 *     from a base 0x1c into the power management block
 *     (UPSTREAM_DTB_REGS_OFFSET), so 0x1c, 0x20, 0x24 here; password
 *     0x5a in bits 31:24; timer mask 0x000fffff, seconds << 16; WRCFG
 *     clear 0xffffffcf, full reset 0x20, stop value 0x102.
 * [M] Pi 4 and Pi 5: the timer counts down at 62500 ticks/s, not the
 *     65536 the "seconds << 16" of bcmwd implies (Pi 5: 62498.3 to
 *     62498.6, 3 of 3).
 * [M] Pi 5: the firmware's device tree names the block "brcm,bcm2712-pm"
 *     at 0x107d200000, 0x308 bytes.  With this layout, watchdogd -t 8
 *     armed it (8.6 s, 2^33 ns) and, stopped, let it reset the board (2 of 2).
 *     No vendor document describes the BCM2712 PM registers.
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

#define	RPIWDOG_TICKS_PER_SEC	62500

/* Register index in a uint32_t array. */
#define	RPIWDOG_IDX(reg)	((reg) / sizeof(uint32_t))

#endif /* _RPIWDOG_REG_H_ */
