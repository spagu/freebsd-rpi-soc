/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The GPCLK register sequences, over a table of register accessors so
 * the host tests run them on a model of the clock generator.  Only the
 * CM_GP0..2 CTL and DIV registers are touched.  None of the functions
 * locks; the caller serialises.
 *
 * The sequences follow the datasheet's rules [R: BCM2835 ARM Peripherals
 * section 6.3, register tables]: SRC, MASH and DIV are not changed while
 * BUSY is set, and MASH and SRC are not changed in the write that sets
 * ENAB.  So a change is: clear ENAB, wait for BUSY to drop, write DIV,
 * write CTL without ENAB, then set ENAB and wait for BUSY.  KILL, which
 * the datasheet marks as test and debug only, is never used.
 */

#ifndef _RPICLK_HW_H_
#define	_RPICLK_HW_H_

#include "rpiclk_calc.h"

/* The datasheet gives no stop time; the wait is bounded, 100 x 100 us. */
#define	RPICLK_POLLS		100
#define	RPICLK_POLL_US		100u

struct rpiclkOps {
	uint32_t	(*read)(void *ctx, uint32_t off);
	void		(*write)(void *ctx, uint32_t off, uint32_t val);
	void		(*delayUs)(void *ctx, unsigned us);
	void		*ctx;
};

/*
 * Read the configuration of `unit` (EINVAL for a bad unit).  `*busy` may
 * be NULL.
 */
int	rpiclkHwRead(const struct rpiclkOps *ops, uint32_t unit,
	    struct rpiclkCfg *cfg, bool *busy);

/*
 * Stop the clock: clear ENAB, keep SRC, MASH and FLIP, wait for BUSY to
 * drop.  A clock that is neither enabled nor busy is not written.
 * ETIMEDOUT when BUSY stays set.
 */
int	rpiclkHwStop(const struct rpiclkOps *ops, uint32_t unit);

/*
 * Put `cfg` on the clock: stop, write DIV, write CTL without ENAB and,
 * if cfg->enable, set ENAB and wait for BUSY to come up.  The caller
 * has checked cfg (rpiclkCheck).  ETIMEDOUT when a wait runs out; the
 * registers are then left as written.
 */
int	rpiclkHwApply(const struct rpiclkOps *ops, uint32_t unit,
	    const struct rpiclkCfg *cfg);

#endif /* _RPICLK_HW_H_ */
