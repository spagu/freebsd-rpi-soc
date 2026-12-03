/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Temperature conversion that does not depend on the kernel: the raw
 * register value to milli-degrees Celsius with its validity and range
 * check, milli-degrees to decikelvin, and the choice between the
 * coefficients of the board's device tree and those of the profile.
 *
 * Kernel-independent: the host tests run it.
 */

#ifndef _RPITEMP_CONV_H_
#define	_RPITEMP_CONV_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

#include "rpisoc_board.h"

/* Plausible readings, in milli-degrees Celsius: -40 C to 150 C. */
#define	RPITEMP_MIN_MILLIC	(-40000)
#define	RPITEMP_MAX_MILLIC	150000

/* milliC = offset + slope * code */
struct rpitempCoeff {
	int32_t	slope;
	int32_t	offset;
};

enum rpitempCoeffSource {
	RPITEMP_COEFF_PROFILE,	/* the board profile's numbers */
	RPITEMP_COEFF_DT,	/* /thermal-zones/cpu-thermal "coefficients" */
};

enum rpitempReading {
	RPITEMP_OK,
	RPITEMP_INVALID,	/* the sensor's valid bits are clear */
	RPITEMP_IMPLAUSIBLE,	/* valid, but outside the plausible range */
};

/* The size in bytes of the "coefficients" property: two 32-bit cells. */
#define	RPITEMP_COEFF_BYTES	8

/*
 * The signed value of a 32-bit cell, two's complement (the device tree
 * writes (-487) as 0xfffffe19).
 */
int32_t rpitempCellToInt32(uint32_t cell);

/*
 * Choose the coefficients.  `cells` are the two cells of the "coefficients"
 * property in HOST byte order, which is what OF_getencprop() delivers
 * (the property itself is big-endian); `len` is the property's length in
 * bytes, or -1 if the property is absent.  The device tree's numbers are
 * used only when len == RPITEMP_COEFF_BYTES, cells is not NULL and the
 * slope is not zero; anything else gives the profile's numbers.  `out`
 * is always filled.
 */
enum rpitempCoeffSource rpitempChooseCoeff(
		    const struct rpisocTempProfile *profile,
		    const uint32_t *cells, int len, struct rpitempCoeff *out);

/*
 * Convert a raw register value.  RPITEMP_INVALID when
 * (raw & validMask) == 0; otherwise
 *	milliC = offset + slope * (raw & codeMask)
 * in 64-bit arithmetic, RPITEMP_IMPLAUSIBLE when it is outside
 * [RPITEMP_MIN_MILLIC, RPITEMP_MAX_MILLIC].  *milliC is written only for
 * RPITEMP_OK.
 */
enum rpitempReading rpitempRawToMilliC(const struct rpisocTempProfile *profile,
		    const struct rpitempCoeff *coeff, uint32_t raw,
		    int32_t *milliC);

/*
 * Milli-degrees Celsius to decikelvin (the "IK" sysctl format), rounded
 * to the nearest tenth, halves up.  A result below 0 is given as 0.
 */
int rpitempMilliCToDeciKelvin(int32_t milliC);

#endif /* _RPITEMP_CONV_H_ */
