/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* PMIC register rules and conversions.  See rpipmic_conv.h. */

#ifdef _KERNEL
#include <sys/param.h>
#else
#include <stddef.h>
#endif

#include "rpipmic_conv.h"

/* 0 C in milli-kelvin. */
#define	RPIPMIC_ZERO_CELSIUS_MILLIK	273150

/* DEC at 25 C, and the datasheet's slope 1.06 as 106 / 100. */
#define	RPIPMIC_CODE_AT_25C	95
#define	RPIPMIC_SLOPE_X100	106

int
rpipmicRegIndex(uint8_t reg)
{

	if (reg < RPIPMIC_REG_TEMP || reg >= RPIPMIC_REG_TEMP + RPIPMIC_NREGS)
		return (-1);
	return (reg - RPIPMIC_REG_TEMP);
}

int
rpipmicAddrChoose(uint8_t profileAddr, int tunable)
{
	int addr = (tunable > 0) ? tunable : profileAddr;

	if (addr < RPIPMIC_ADDR_MIN || addr > RPIPMIC_ADDR_MAX)
		return (0);
	return (addr);
}

bool
rpipmicBusMatch(int tunable, int unit)
{

	return (tunable < 0 || tunable == unit);
}

enum rpipmicReading
rpipmicCodeToMilliC(uint8_t code, int32_t *milliC)
{
	int64_t num, value;

	num = ((int64_t)code - RPIPMIC_CODE_AT_25C) * 100000;
	/* Round half away from zero. */
	num += (num < 0) ? -(RPIPMIC_SLOPE_X100 / 2) : RPIPMIC_SLOPE_X100 / 2;
	value = 25000 + num / RPIPMIC_SLOPE_X100;
	if (value < RPIPMIC_MIN_MILLIC || value > RPIPMIC_MAX_MILLIC)
		return (RPIPMIC_IMPLAUSIBLE);
	*milliC = (int32_t)value;
	return (RPIPMIC_OK);
}

int
rpipmicMilliCToDeciKelvin(int32_t milliC)
{
	int64_t milliK = (int64_t)milliC + RPIPMIC_ZERO_CELSIUS_MILLIK;

	if (milliK < 0)
		return (0);
	return ((int)((milliK + 50) / 100));
}

bool
rpipmicCacheFresh(bool have, int64_t now, int64_t last, int64_t interval)
{

	return (have && now >= last && now - last < interval);
}
