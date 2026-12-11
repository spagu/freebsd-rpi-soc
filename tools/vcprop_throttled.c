/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * get_throttled answer as named flags.  See vcprop_throttled.h.
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vcprop_throttled.h"

#define	VCPROP_THROTTLED_PREFIX	"throttled=0x"

static const char *const vcpropThrottledNames[VCPROP_THROTTLED_FLAGS] = {
	"under-voltage",
	"arm-frequency-capped",
	"throttled",
	"soft-temperature-limit",
};

int
vcpropThrottledParse(const char *text, uint32_t *bits)
{
	const size_t prefixLen = sizeof(VCPROP_THROTTLED_PREFIX) - 1;
	unsigned long long v;
	char *end;

	if (strncmp(text, VCPROP_THROTTLED_PREFIX, prefixLen) != 0 ||
	    !isxdigit((unsigned char)text[prefixLen]))
		return (EINVAL);
	errno = 0;
	v = strtoull(text + prefixLen, &end, 16);
	if (errno != 0 || v > UINT32_MAX)
		return (EINVAL);
	while (isspace((unsigned char)*end))
		end++;
	if (*end != '\0')
		return (EINVAL);
	*bits = (uint32_t)v;
	return (0);
}

int
vcpropThrottledFormat(uint32_t bits, int since, char *out, size_t outLen)
{
	size_t used;
	int i, shift;

	shift = since != 0 ? VCPROP_THROTTLED_SINCE_SHIFT : 0;
	used = (size_t)snprintf(out, outLen, "%s:", since != 0 ?
	    "since-boot" : "now");
	for (i = 0; i < VCPROP_THROTTLED_FLAGS && used < outLen; i++)
		used += (size_t)snprintf(out + used, outLen - used, " %s=%s",
		    vcpropThrottledNames[i],
		    ((bits >> (shift + i)) & 1) != 0 ? "yes" : "no");
	return (used < outLen ? 0 : ENOSPC);
}
