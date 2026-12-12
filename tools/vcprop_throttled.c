/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * get_throttled answer as named flags.  See vcprop_throttled.h.
 */

#include <errno.h>
#include <stdio.h>

#include "vcprop_throttled.h"

static const char *const vcpropThrottledNames[RPISOC_THROTTLED_FLAGS] = {
	"under-voltage",
	"arm-frequency-capped",
	"throttled",
	"soft-temperature-limit",
};

int
vcpropThrottledFormat(uint32_t bits, int since, char *out, size_t outLen)
{
	size_t used;
	int i, shift;

	shift = since != 0 ? RPISOC_THROTTLED_SINCE_SHIFT : 0;
	used = (size_t)snprintf(out, outLen, "%s:", since != 0 ?
	    "since-boot" : "now");
	for (i = 0; i < RPISOC_THROTTLED_FLAGS && used < outLen; i++)
		used += (size_t)snprintf(out + used, outLen - used, " %s=%s",
		    vcpropThrottledNames[i],
		    ((bits >> (shift + i)) & 1) != 0 ? "yes" : "no");
	return (used < outLen ? 0 : ENOSPC);
}
