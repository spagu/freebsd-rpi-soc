/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * GPCLK0-2 of the BCM2835 family: register words, divider maths and the
 * rules for changing a clock.  Kernel-independent (host tests,
 * tests/test_clk.c).
 *
 * Register facts [R: Broadcom "BCM2835 ARM Peripherals" section 6.3 and
 * "BCM2711 ARM Peripherals" section 5.4, tables of the General Purpose
 * Clocks]: CM_GP0CTL/DIV at clock manager offsets 0x70/0x74, GP1 at
 * 0x78/0x7c, GP2 at 0x80/0x84; password 0x5a in bits 31:24; CTL has
 * MASH 10:9, FLIP 8, BUSY 7, KILL 5, ENAB 4, SRC 3:0; DIV has DIVI 23:12
 * and DIVF 11:0.  The MASH limits are table "Effect of MASH Filter on
 * Frequency"; the two datasheets print its min and max columns the
 * other way round, the BCM2711 one is the consistent one and is used.
 */

#ifndef _RPICLK_CALC_H_
#define	_RPICLK_CALC_H_

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#include "rpisoc_board.h"

#define	RPICLK_UNITS		3
#define	RPICLK_CTL_BASE		0x70u	/* CM_GP0CTL in the clock manager */
#define	RPICLK_UNIT_STRIDE	0x08u	/* CTL, DIV; next unit */
#define	RPICLK_WINDOW_LEN	0x18u	/* CM_GP0CTL .. CM_GP2DIV */

#define	RPICLK_PASSWD		0x5a000000u
#define	RPICLK_CTL_MASH_SHIFT	9
#define	RPICLK_CTL_FLIP		(1u << 8)
#define	RPICLK_CTL_BUSY		(1u << 7)
#define	RPICLK_CTL_ENAB		(1u << 4)
#define	RPICLK_CTL_SRC_MASK	0xfu
#define	RPICLK_DIVI_SHIFT	12
#define	RPICLK_DIVI_MAX		0xfffu
#define	RPICLK_DIVF_SHIFT	12	/* DIVF counts 1/4096 [M] */
#define	RPICLK_DIVF_MAX		0xfffu
#define	RPICLK_MASH_MAX		3u
#define	RPICLK_MASH_MAX_HZ	25000000u	/* "not exposed to" more */

/* Clock sources by CTL.SRC. */
#define	RPICLK_SRC_OSC		1u
#define	RPICLK_SRC_PLLD		6u

/* What a CTL and DIV pair holds. */
struct rpiclkCfg {
	uint32_t	src;
	uint32_t	mash;
	uint32_t	divi;
	uint32_t	divf;
	bool		flip;
	bool		enable;
};

/* Register offsets of `unit` in the clock manager; 0 for a bad unit. */
uint32_t rpiclkCtlOff(uint32_t unit);
uint32_t rpiclkDivOff(uint32_t unit);

/* The CTL word for `cfg`, password included; ENAB only if `withEnab`. */
uint32_t rpiclkCtlWord(const struct rpiclkCfg *cfg, bool withEnab);
/* The DIV word, password included. */
uint32_t rpiclkDivWord(const struct rpiclkCfg *cfg);
/* Parse a CTL and a DIV word read back from the registers. */
void	rpiclkParse(uint32_t ctl, uint32_t div, struct rpiclkCfg *cfg);
/* BUSY of a CTL word read back. */
bool	rpiclkBusy(uint32_t ctl);

/* Name of a CTL.SRC value ("gnd" for 0 and 8-15); "unknown" above 15. */
const char *rpiclkSrcName(uint32_t src);
/* The value of a name offered to userland ("osc", "plld"); EINVAL else. */
int	rpiclkSrcParse(const char *name, uint32_t *src);
/* Rate of source `src` on the board's profile; 0 when it is not known. */
uint32_t rpiclkSrcHz(const struct rpisocGpclkProfile *p, uint32_t src);

/* Smallest DIVI the MASH stage count allows; 0 for an invalid count. */
uint32_t rpiclkMinDivi(uint32_t mash);
/* Average output in Hz (rounded down); 0 when DIVI is 0. */
uint32_t rpiclkAvgHz(uint32_t srcHz, const struct rpiclkCfg *cfg);
/* Highest frequency the output spreads to, in Hz; 0 when DIVI is 0. */
uint32_t rpiclkMaxHz(uint32_t srcHz, const struct rpiclkCfg *cfg);

/*
 * Check the whole configuration against a source of `srcHz`:
 *	EINVAL	unknown source rate (0), a MASH count above 3, DIVI below
 *		the MASH minimum, DIVF above 1023
 *	ERANGE	DIVI above 4095, or MASH on and the highest frequency above
 *		25 MHz
 */
int	rpiclkCheck(uint32_t srcHz, const struct rpiclkCfg *cfg);

/*
 * Check a configuration written while the clock is off: only that the
 * source rate is known and the MASH count valid (the divider is checked
 * when the clock is enabled).  When cfg->enable the full check.
 */
int	rpiclkCheckChange(uint32_t srcHz, const struct rpiclkCfg *cfg);

/*
 * Fill DIVI and DIVF of `cfg` (its src, mash and flags are kept) for the
 * nearest rate to `targetHz` from `srcHz`, then rpiclkCheck() it.
 * EINVAL for a target of 0 or one that needs DIVI below the minimum.
 */
int	rpiclkCalc(uint32_t srcHz, uint32_t targetHz, struct rpiclkCfg *cfg);

/*
 * 0 when a write to the unit may go ahead: EPERM when control is not
 * allowed (hw.rpiclk.allow_control 0), EBUSY when the unit was running
 * when the module attached.  The firmware starts clocks the board needs
 * (on the Pi 3 B GP1 at 25 MHz and GP2 at 32768 Hz [M]); they are left
 * alone.
 */
int	rpiclkCheckControl(int allowControl, const struct rpiclkCfg *found);

/* True when the module changed the clock and it is not as found. */
bool	rpiclkNeedsRestore(bool changed, const struct rpiclkCfg *found,
	    const struct rpiclkCfg *now);

/*
 * Translate bus address `addr` by one device tree `ranges` entry
 * (child bus address, parent address, size).  False when outside it.
 */
bool	rpiclkTranslate(uint64_t addr, uint64_t childBase,
	    uint64_t parentBase, uint64_t size, uint64_t *phys);

/*
 * Translate through a whole `ranges` property of `nCells` 32-bit cells,
 * as entries of childCells + parentCells + sizeCells.  nCells 0 (an empty
 * `ranges;`) is the identity map.  False when no entry holds `addr` or
 * the cell counts do not fit the property.
 */
bool	rpiclkRangesTranslate(const uint32_t *cells, size_t nCells,
	    unsigned childCells, unsigned parentCells, unsigned sizeCells,
	    uint64_t addr, uint64_t *phys);

#endif /* _RPICLK_CALC_H_ */
