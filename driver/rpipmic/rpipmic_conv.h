/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The parts of rpipmic that do not depend on the kernel: which registers
 * of the MxL7704 PMIC may be read, the choice of its I2C address and bus,
 * the conversion of the 8-bit temperature code, and the rule for reusing
 * a reading.
 *
 * Numbers: MaxLinear MxL7704 datasheet Rev 1B, p. 26 [R]: 7-bit I2C
 * address 0x2D; register 0x1B temperature, 0x1C AN0, 0x1D AN1; 8-bit
 * ADC; temperature code DEC = (T - 25) * 1.06 + 95, T in degrees Celsius.
 *
 * The module sends nothing but the three register numbers below, as the
 * register pointer of a read.  There is no function here that names a
 * data byte for the device.
 *
 * Kernel-independent: the host tests run it (tests/test_pmic.c).
 */

#ifndef _RPIPMIC_CONV_H_
#define	_RPIPMIC_CONV_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stdbool.h>
#include <stdint.h>
#endif

#define	RPIPMIC_REG_TEMP	0x1b
#define	RPIPMIC_REG_AN0		0x1c
#define	RPIPMIC_REG_AN1		0x1d
#define	RPIPMIC_NREGS		3

/* 7-bit addresses outside this range are reserved by the I2C standard. */
#define	RPIPMIC_ADDR_MIN	0x08
#define	RPIPMIC_ADDR_MAX	0x77

/* iicbus(4) takes the 7-bit address shifted left by one. */
#define	RPIPMIC_BUS_ADDR(addr7)	((uint32_t)(addr7) << 1)

/* Plausible readings, in milli-degrees Celsius: -40 C to 150 C. */
#define	RPIPMIC_MIN_MILLIC	(-40000)
#define	RPIPMIC_MAX_MILLIC	150000

enum rpipmicReading {
	RPIPMIC_OK,
	RPIPMIC_IMPLAUSIBLE,	/* outside the plausible range */
};

/*
 * The slot (0 to RPIPMIC_NREGS - 1) of a register the module may read, or
 * -1 for any other register number, which is never sent.
 */
int rpipmicRegIndex(uint8_t reg);

/*
 * The 7-bit address to use: `tunable` (hw.rpipmic.addr) when it is above
 * 0, the profile's `profileAddr` when the tunable is 0 or negative.  0
 * (refuse) when the chosen address is outside RPIPMIC_ADDR_MIN ..
 * RPIPMIC_ADDR_MAX, which includes "no address at all".
 */
int rpipmicAddrChoose(uint8_t profileAddr, int tunable);

/* Whether the iicbus of unit `unit` is wanted: `tunable` below 0 is any. */
bool rpipmicBusMatch(int tunable, int unit);

/*
 * Temperature code to milli-degrees Celsius, the inverse of the
 * datasheet's DEC = (T - 25) * 1.06 + 95:
 *	milliC = 25000 + (code - 95) * 100000 / 106
 * rounded to the nearest milli-degree, halves away from zero.
 * RPIPMIC_IMPLAUSIBLE outside [RPIPMIC_MIN_MILLIC, RPIPMIC_MAX_MILLIC]
 * (this includes the codes 0x00 and 0xff of a bus that is stuck).
 * *milliC is written only for RPIPMIC_OK.
 */
enum rpipmicReading rpipmicCodeToMilliC(uint8_t code, int32_t *milliC);

/*
 * Milli-degrees Celsius to decikelvin (the "IK" sysctl format), rounded
 * to the nearest tenth, halves up; below 0 K it is 0.
 */
int rpipmicMilliCToDeciKelvin(int32_t milliC);

/*
 * Whether a reading taken at `last` may still be used at `now`: `have`,
 * the clock not gone back, and less than `interval` since.  The unit is
 * the caller's.
 */
bool rpipmicCacheFresh(bool have, int64_t now, int64_t last, int64_t interval);

#endif /* _RPIPMIC_CONV_H_ */
