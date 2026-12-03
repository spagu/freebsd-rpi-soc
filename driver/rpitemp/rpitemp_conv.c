/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Temperature conversion.  See rpitemp_conv.h. */

#ifdef _KERNEL
#include <sys/param.h>
#else
#include <stddef.h>
#endif

#include "rpitemp_conv.h"

/* 0 C in milli-kelvin. */
#define	RPITEMP_ZERO_CELSIUS_MILLIK	273150

int32_t
rpitempCellToInt32(uint32_t cell)
{

	if ((cell & 0x80000000u) == 0)
		return ((int32_t)cell);
	return (-(int32_t)(~cell) - 1);
}

enum rpitempCoeffSource
rpitempChooseCoeff(const struct rpisocTempProfile *profile,
    const uint32_t *cells, int len, struct rpitempCoeff *out)
{

	if (cells != NULL && len == RPITEMP_COEFF_BYTES &&
	    rpitempCellToInt32(cells[0]) != 0) {
		out->slope = rpitempCellToInt32(cells[0]);
		out->offset = rpitempCellToInt32(cells[1]);
		return (RPITEMP_COEFF_DT);
	}
	out->slope = profile->slope;
	out->offset = profile->offset;
	return (RPITEMP_COEFF_PROFILE);
}

enum rpitempReading
rpitempRawToMilliC(const struct rpisocTempProfile *profile,
    const struct rpitempCoeff *coeff, uint32_t raw, int32_t *milliC)
{
	int64_t value;

	if ((raw & profile->validMask) == 0)
		return (RPITEMP_INVALID);
	value = (int64_t)coeff->offset +
	    (int64_t)coeff->slope * (int64_t)(raw & profile->codeMask);
	if (value < RPITEMP_MIN_MILLIC || value > RPITEMP_MAX_MILLIC)
		return (RPITEMP_IMPLAUSIBLE);
	*milliC = (int32_t)value;
	return (RPITEMP_OK);
}

int
rpitempMilliCToDeciKelvin(int32_t milliC)
{
	int64_t milliK = (int64_t)milliC + RPITEMP_ZERO_CELSIUS_MILLIK;

	if (milliK < 0)
		return (0);
	return ((int)((milliK + 50) / 100));
}
