/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * The answer of the firmware's `get_throttled` command as named flags, for
 * the tool.  Parsing and the bit layout are in
 * driver/common/rpisoc_gencmd.h.  Host tests in tests/test_vcgencmd.c.
 */

#ifndef _VCPROP_THROTTLED_H_
#define	_VCPROP_THROTTLED_H_

#include <stddef.h>
#include <stdint.h>

#include "rpisoc_gencmd.h"

/*
 * One line, without newline, for the half of bits selected by `since`
 * (0: bits 0 to 3, now; else bits 16 to 19, since boot), for example
 * "now: under-voltage=no arm-frequency-capped=yes throttled=no
 * soft-temperature-limit=no" on one line.  0, or ENOSPC when outLen is
 * too small.
 */
int vcpropThrottledFormat(uint32_t bits, int since, char *out, size_t outLen);

#endif /* _VCPROP_THROTTLED_H_ */
