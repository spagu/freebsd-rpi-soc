/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The table of CPU frequency levels.  Kernel-independent (host tests).
 */

#ifndef _RPIFREQ_LEVELS_H_
#define	_RPIFREQ_LEVELS_H_

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/stdint.h>
#else
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPIFREQ_MAX_LEVELS	64
#define	RPIFREQ_STEP_DEFAULT	100	/* MHz, hw.rpifreq.step_mhz */

/*
 * Fill `out` (cap entries) with MHz values descending from maxMhz by
 * stepMhz while above minMhz, then minMhz; max and min are always in.
 * minMhz == maxMhz gives one level.  Returns the number of levels, or 0
 * when minMhz is 0, minMhz > maxMhz, stepMhz is 0, or the table would
 * not fit in cap (out is then untouched).
 */
size_t rpifreqLevels(uint32_t minMhz, uint32_t maxMhz, uint32_t stepMhz,
	    uint32_t *out, size_t cap);

/* Hz to whole MHz, rounded to nearest. */
uint32_t rpifreqHzToMhz(uint32_t hz);

/* MHz to Hz; 0 if the result does not fit in 32 bits. */
uint32_t rpifreqMhzToHz(uint32_t mhz);

#endif /* _RPIFREQ_LEVELS_H_ */
