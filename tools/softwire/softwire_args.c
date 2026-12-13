/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Command string parsing; see softwire_args.h. */

#include "softwire_args.h"
#include "softwire_mirror.h"

static bool
softwireIsBlank(char c)
{

	return (c == ' ' || c == '\t' || c == '\n');
}

static const char *
softwireSkip(const char *s)
{

	while (softwireIsBlank(*s))
		s++;
	return (s);
}

/* Value of a hex digit, -1 for any other character. */
static int
softwireHexDigit(char c)
{

	if (c >= '0' && c <= '9')
		return (c - '0');
	if (c >= 'a' && c <= 'f')
		return (c - 'a' + 10);
	if (c >= 'A' && c <= 'F')
		return (c - 'A' + 10);
	return (-1);
}

/*
 * An unsigned number in `base` (10 or 16) at *s, at least one digit and
 * at most `maxDigits`; *s moves past it.  False otherwise.
 */
static bool
softwireNumber(const char **s, unsigned int base, unsigned int maxDigits,
    unsigned int *value)
{
	const char *p = *s;
	unsigned int n = 0, v = 0;
	int d;

	if (base == 16 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
		p += 2;
	while ((d = softwireHexDigit(*p)) >= 0 && (unsigned int)d < base) {
		if (++n > maxDigits)
			return (false);
		v = v * base + (unsigned int)d;
		p++;
	}
	if (n == 0)
		return (false);
	*s = p;
	*value = v;
	return (true);
}

/* A number that is followed by a blank or the end of the string. */
static bool
softwireWord(const char **s, unsigned int base, unsigned int *value)
{

	if (!softwireNumber(s, base, 4, value))
		return (false);
	return (**s == '\0' || softwireIsBlank(**s));
}

enum softwireCmd
softwireParseMirror(const char *s, struct softwireMirrorArgs *a)
{
	unsigned int src, dst, ms;

	s = softwireSkip(s);
	if (s[0] == 's' && s[1] == 't' && s[2] == 'o' && s[3] == 'p' &&
	    *softwireSkip(s + 4) == '\0')
		return (SOFTWIRE_CMD_STOP);
	if (!softwireWord(&s, 10, &src))
		return (SOFTWIRE_CMD_BAD);
	s = softwireSkip(s);
	if (!softwireWord(&s, 10, &dst))
		return (SOFTWIRE_CMD_BAD);
	s = softwireSkip(s);
	if (!softwireWord(&s, 10, &ms))
		return (SOFTWIRE_CMD_BAD);
	if (*softwireSkip(s) != '\0' || src >= 64 || dst >= 64 || src == dst ||
	    ms == 0 || ms > SOFTWIRE_MIRROR_MS_MAX)
		return (SOFTWIRE_CMD_BAD);
	a->src = src;
	a->dst = dst;
	a->ms = ms;
	return (SOFTWIRE_CMD_START);
}

/* The bytes after "w": pairs of hex digits, blanks allowed between. */
static int
softwireParseBytes(const char **s, struct softwireXfer *x)
{
	const char *p = *s;
	int hi, lo;

	for (;;) {
		p = softwireSkip(p);
		hi = softwireHexDigit(*p);
		if (hi < 0)
			break;
		lo = softwireHexDigit(p[1]);
		if (lo < 0 || x->nWrite >= SOFTWIRE_I2C_MAX)
			return (-1);
		x->wr[x->nWrite++] = (uint8_t)(hi * 16 + lo);
		p += 2;
	}
	*s = p;
	return (0);
}

int
softwireParseI2c(const char *s, struct softwireXfer *x)
{
	unsigned int value;

	x->hasWrite = 0;
	x->nWrite = 0;
	x->hasRead = 0;
	x->nRead = 0;
	s = softwireSkip(s);
	if (!softwireWord(&s, 16, &value) || value > 0x7f)
		return (-1);
	x->addr = value;
	s = softwireSkip(s);
	if (*s == 'w') {
		x->hasWrite = 1;
		s++;
		if (softwireParseBytes(&s, x) != 0)
			return (-1);
	}
	if (*s == 'r') {
		s = softwireSkip(s + 1);
		if (!softwireWord(&s, 10, &value) || value == 0 ||
		    value > SOFTWIRE_I2C_MAX)
			return (-1);
		x->hasRead = 1;
		x->nRead = value;
		s = softwireSkip(s);
	}
	if (*s != '\0' || (!x->hasWrite && !x->hasRead))
		return (-1);
	return (0);
}
