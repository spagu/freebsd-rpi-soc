/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * Command-string value buffer and get_throttled answer.  See
 * rpisoc_gencmd.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <string.h>
#endif

#include "rpisoc_gencmd.h"

#define	RPISOC_GENCMD_STATUS_BYTES	sizeof(uint32_t)
#define	RPISOC_THROTTLED_PREFIX	"throttled=0x"

size_t
rpisocGencmdValBuild(uint32_t *val, size_t valWords, const char *cmd)
{
	size_t textLen;

	if (val == NULL)
		return (0);
	textLen = strlen(cmd) + 1;
	if (textLen > RPISOC_GENCMD_VAL_BYTES - RPISOC_GENCMD_STATUS_BYTES ||
	    valWords < RPISOC_GENCMD_VAL_WORDS)
		return (0);
	memset(val, 0, RPISOC_GENCMD_VAL_BYTES);
	memcpy(&val[1], cmd, textLen);
	return (RPISOC_GENCMD_STATUS_BYTES + textLen);
}

int
rpisocGencmdValDecode(const uint32_t *val, size_t valBytes,
    struct rpisocGencmdReply *rp)
{
	const char *text, *nul;
	size_t avail;

	if (valBytes < RPISOC_GENCMD_STATUS_BYTES ||
	    valBytes > RPISOC_GENCMD_VAL_BYTES)
		return (EINVAL);
	memset(rp, 0, sizeof(*rp));
	rp->status = val[0];
	/*
	 * The text runs to its NUL within the value buffer.  The length
	 * word is not used: the Pi 3 B firmware answers 4, the status word
	 * alone, with the text after it [M].
	 */
	avail = valBytes - RPISOC_GENCMD_STATUS_BYTES;
	text = (const char *)&val[1];
	nul = memchr(text, '\0', avail);
	if (nul != NULL)
		avail = (size_t)(nul - text);
	else
		rp->truncated = avail > 0;
	memcpy(rp->text, text, avail);
	rp->text[avail] = '\0';
	return (0);
}

/* The value of a hex digit, or -1. */
static int
rpisocHexDigit(char c)
{

	if (c >= '0' && c <= '9')
		return (c - '0');
	if (c >= 'a' && c <= 'f')
		return (c - 'a' + 10);
	if (c >= 'A' && c <= 'F')
		return (c - 'A' + 10);
	return (-1);
}

int
rpisocThrottledParse(const char *text, uint32_t *bits)
{
	const size_t prefixLen = sizeof(RPISOC_THROTTLED_PREFIX) - 1;
	uint64_t v = 0;
	int digit;

	if (strncmp(text, RPISOC_THROTTLED_PREFIX, prefixLen) != 0)
		return (EINVAL);
	text += prefixLen;
	if (rpisocHexDigit(*text) < 0)
		return (EINVAL);
	while ((digit = rpisocHexDigit(*text)) >= 0) {
		v = (v << 4) | (uint64_t)digit;
		if (v > 0xffffffffu)
			return (EINVAL);
		text++;
	}
	while (*text == ' ' || (*text >= '\t' && *text <= '\r'))
		text++;
	if (*text != '\0')
		return (EINVAL);
	*bits = (uint32_t)v;
	return (0);
}
