/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* GPFSEL decoding; see rpibscs_pin.h.  Encodings: bcm2835_gpio.c [R]. */

#include "rpibscs_pin.h"

unsigned int
rpibscsPinFunc(volatile uint32_t *gpfsel, unsigned int pin)
{

	return ((gpfsel[pin / 10] >> ((pin % 10) * 3)) & 7);
}

const char *
rpibscsFuncName(unsigned int fsel)
{
	static const char *const names[8] = {
		"input", "output", "alt5", "alt4",
		"alt0", "alt1", "alt2", "alt3"
	};

	return (fsel < 8 ? names[fsel] : "?");
}

int
rpibscsPinsCheck(volatile uint32_t *gpfsel, const uint8_t *pins,
    unsigned int n, unsigned int want, unsigned int *got)
{
	unsigned int i, func;

	for (i = 0; i < n; i++) {
		func = rpibscsPinFunc(gpfsel, pins[i]);
		if (func != want) {
			*got = func;
			return ((int)i);
		}
	}
	return (-1);
}
