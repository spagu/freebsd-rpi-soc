/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The answer of the firmware's `get_throttled` command, "throttled=0x...",
 * as named flags.  Bits 0 to 3 say what holds now, bits 16 to 19 what
 * happened since boot: under-voltage, ARM frequency capped, throttled,
 * soft temperature limit [R: Raspberry Pi vcgencmd documentation].
 * Host tests in tests/test_vcgencmd.c.
 */

#ifndef _VCPROP_THROTTLED_H_
#define	_VCPROP_THROTTLED_H_

#include <stddef.h>
#include <stdint.h>

#define	VCPROP_THROTTLED_FLAGS		4	/* flags per half */
#define	VCPROP_THROTTLED_SINCE_SHIFT	16	/* "since boot" half */

/*
 * Parse "throttled=0x<hex>" (trailing white space allowed) into *bits.
 * 0, or EINVAL: no prefix, no hex digits, more than 32 bits, or junk after.
 */
int vcpropThrottledParse(const char *text, uint32_t *bits);

/*
 * One line, without newline, for the half of bits selected by `since`
 * (0: bits 0 to 3, now; else bits 16 to 19, since boot), for example
 * "now: under-voltage=no arm-frequency-capped=yes throttled=no
 * soft-temperature-limit=no" on one line.  0, or ENOSPC when outLen is
 * too small.
 */
int vcpropThrottledFormat(uint32_t bits, int since, char *out, size_t outLen);

#endif /* _VCPROP_THROTTLED_H_ */
