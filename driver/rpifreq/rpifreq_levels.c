/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Level table and unit conversion.  See rpifreq_levels.h.
 */

#include "rpifreq_levels.h"

#define	RPIFREQ_HZ_PER_MHZ	1000000u

size_t
rpifreqLevels(uint32_t minMhz, uint32_t maxMhz, uint32_t stepMhz,
    uint32_t *out, size_t cap)
{
	uint64_t count;
	size_t i;
	uint32_t mhz;

	if (minMhz == 0 || minMhz > maxMhz || stepMhz == 0 || out == NULL)
		return (0);

	/* Levels above min, stepping down from max, plus min itself. */
	count = 1 + ((uint64_t)maxMhz - minMhz + stepMhz - 1) / stepMhz;
	if (count > cap)
		return (0);

	mhz = maxMhz;
	for (i = 0; i + 1 < count; i++) {
		out[i] = mhz;
		mhz -= stepMhz;
	}
	out[count - 1] = minMhz;
	return ((size_t)count);
}

uint32_t
rpifreqHzToMhz(uint32_t hz)
{

	return ((uint32_t)(((uint64_t)hz + RPIFREQ_HZ_PER_MHZ / 2) /
	    RPIFREQ_HZ_PER_MHZ));
}

uint32_t
rpifreqMhzToHz(uint32_t mhz)
{
	uint64_t hz = (uint64_t)mhz * RPIFREQ_HZ_PER_MHZ;

	return (hz > UINT32_MAX ? 0 : (uint32_t)hz);
}
