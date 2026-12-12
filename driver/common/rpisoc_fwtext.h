/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Parsers of the firmware's measurement answers: `measure_temp pmic` and
 * `pmic_read_adc`.  Kernel-independent (host tests in tests/test_fwtext.c).
 *
 * measure_temp answers "temp=<value>'C", e.g. "temp=49.4'C" [M: Pi 3 B,
 * `vcprop gencmd measure_temp`]; `measure_temp pmic` is taken to answer the
 * same form on the Pi 5 [U: not read on a Pi 5 yet].
 *
 * pmic_read_adc answers one line per rail, a name, a channel number in
 * brackets and the value with its unit, as the vendor's power-supplies
 * documentation shows it [R], for example
 *	3V3_SYS_A current(1)=0.09284A
 *	EXT5V_V volt(24)=4.9648V
 * [U: the exact text, the rail names and the channel numbers are not read
 * on a Pi 5 yet; the parser takes any name of [A-Za-z0-9_], does not use
 * the channel number and ignores lines that are not of this form, so a
 * rail the firmware adds or renames is picked up as it is].
 */

#ifndef _RPISOC_FWTEXT_H_
#define	_RPISOC_FWTEXT_H_

#ifdef _KERNEL
#include <sys/types.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#endif

#define	RPISOC_ADC_NAME_MAX	24	/* name bytes with the NUL */
#define	RPISOC_ADC_RAILS_MAX	40

enum rpisocAdcKind {
	RPISOC_ADC_CURRENT = 1,	/* unit A, value in milliamperes */
	RPISOC_ADC_VOLT,	/* unit V, value in millivolts */
};

struct rpisocAdcRail {
	char			name[RPISOC_ADC_NAME_MAX];	/* as the firmware says */
	enum rpisocAdcKind	kind;
	int32_t			milli;	/* mA or mV, rounded */
};

/*
 * Parse "temp=<int>[.<frac>]'C" (trailing white space allowed) into
 * decikelvin, rounded as rpitemp does.  0, or EINVAL: no prefix, no digits,
 * no 'C unit, junk after, or a value outside -273.15 to 1000 degrees.
 */
int rpisocTempParse(const char *text, int32_t *deciKelvin);

/*
 * Read the rails in text into rails[0 .. max-1].  *n gets the count.
 * Lines that are not "<name> current(<n>)=<v>A" or "<name> volt(<n>)=<v>V"
 * are skipped; so is a rail whose name is too long, a repeated name, and
 * every rail past max.  EINVAL when no rail was found (*n 0).
 */
int rpisocAdcParse(const char *text, struct rpisocAdcRail *rails, size_t max,
	    size_t *n);

/*
 * The value of the rail called name in text, in milli units, and its kind
 * in *kind.  ENOENT when no such line, EINVAL when name is empty.
 */
int rpisocAdcFind(const char *text, const char *name, enum rpisocAdcKind *kind,
	    int32_t *milli);

/*
 * The name of a rail without its unit suffix: "3V3_SYS_V" gives
 * "3V3_SYS", "BATT_V" gives "BATT"; a name without _A or _V stays as it is.
 * Writes at most outLen bytes with the NUL; returns the length, or 0 when
 * it does not fit.
 */
size_t rpisocAdcBase(const char *name, char *out, size_t outLen);

#endif /* _RPISOC_FWTEXT_H_ */
