/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/*
 * measure_temp and pmic_read_adc answers.  See rpisoc_fwtext.h.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#else
#include <string.h>
#endif

#include "rpisoc_fwtext.h"
#include "rpisoc_gencmd.h"

#define	RPISOC_TEMP_PREFIX	"temp="
#define	RPISOC_TEMP_UNIT	"'C"
#define	RPISOC_TEMP_MAX_MILLIC	1000000
#define	RPISOC_ZERO_CELSIUS_MILLIK	273150

int
rpisocTempParse(const char *text, int32_t *deciKelvin)
{
	int64_t milliC, milliK;
	int frac, negative = 0;

	if (strncmp(text, RPISOC_TEMP_PREFIX, sizeof(RPISOC_TEMP_PREFIX) - 1)
	    != 0)
		return (EINVAL);
	text += sizeof(RPISOC_TEMP_PREFIX) - 1;
	if (*text == '-') {
		negative = 1;
		text++;
	}
	if (*text < '0' || *text > '9')
		return (EINVAL);
	milliC = 0;
	for (; *text >= '0' && *text <= '9'; text++) {
		milliC = milliC * 10 + (*text - '0');
		if (milliC > RPISOC_TEMP_MAX_MILLIC / 1000)
			return (EINVAL);
	}
	milliC *= 1000;
	if (*text == '.') {
		text++;
		if (*text < '0' || *text > '9')
			return (EINVAL);
		/* Three decimals count, further ones are dropped. */
		for (frac = 100; *text >= '0' && *text <= '9'; text++) {
			milliC += frac * (*text - '0');
			frac /= 10;
		}
	}
	if (strncmp(text, RPISOC_TEMP_UNIT, sizeof(RPISOC_TEMP_UNIT) - 1) != 0)
		return (EINVAL);
	text = rpisocSkipSpace(text + sizeof(RPISOC_TEMP_UNIT) - 1);
	if (*text != '\0')
		return (EINVAL);
	if (negative)
		milliC = -milliC;
	milliK = milliC + RPISOC_ZERO_CELSIUS_MILLIK;
	if (milliK < 0 || milliC > RPISOC_TEMP_MAX_MILLIC)
		return (EINVAL);
	*deciKelvin = (int32_t)((milliK + 50) / 100);
	return (0);
}

static bool
rpisocIsDigit(char c)
{

	return (c >= '0' && c <= '9');
}

static bool
rpisocIsNameChar(char c)
{

	return (rpisocIsDigit(c) || (c >= 'a' && c <= 'z') ||
	    (c >= 'A' && c <= 'Z') || c == '_');
}

#define	RPISOC_ADC_MAX_UNITS	1000000		/* sanity limit, V or A */

/*
 * "<digits>[.<digits>]" with an optional leading '-', as milli units
 * (three decimals count, rounded half away from zero by the fourth).
 */
static const char *
rpisocAdcNumber(const char *p, int32_t *milli)
{
	int64_t v = 0;
	int negative = 0, frac, pos, round = 0;

	if (*p == '-') {
		negative = 1;
		p++;
	}
	if (!rpisocIsDigit(*p))
		return (NULL);
	for (; rpisocIsDigit(*p); p++) {
		v = v * 10 + (*p - '0');
		if (v > RPISOC_ADC_MAX_UNITS)
			return (NULL);
	}
	v *= 1000;
	if (*p == '.') {
		p++;
		if (!rpisocIsDigit(*p))
			return (NULL);
		for (pos = 0, frac = 100; rpisocIsDigit(*p); p++, pos++) {
			if (pos < 3) {
				v += frac * (*p - '0');
				frac /= 10;
			} else if (pos == 3)
				round = *p >= '5';
		}
	}
	v += round;
	*milli = (int32_t)(negative ? -v : v);
	return (p);
}

/*
 * One line, "<name> current(<n>)=<v>A" or "<name> volt(<n>)=<v>V", starting
 * at line and ending at end (the newline or the NUL).  False when it is
 * not of that form.
 */
static bool
rpisocAdcLine(const char *line, const char *end, struct rpisocAdcRail *r)
{
	const char *p = line, *word;
	size_t nameLen;
	char unit;

	while (p < end && (*p == ' ' || *p == '\t'))
		p++;
	for (word = p; p < end && rpisocIsNameChar(*p); p++)
		;
	nameLen = (size_t)(p - word);
	if (nameLen == 0 || nameLen >= RPISOC_ADC_NAME_MAX || p >= end ||
	    (*p != ' ' && *p != '\t'))
		return (false);
	memcpy(r->name, word, nameLen);
	r->name[nameLen] = '\0';
	while (p < end && (*p == ' ' || *p == '\t'))
		p++;
	if ((size_t)(end - p) > 8 && strncmp(p, "current(", 8) == 0) {
		r->kind = RPISOC_ADC_CURRENT;
		unit = 'A';
		p += 8;
	} else if ((size_t)(end - p) > 5 && strncmp(p, "volt(", 5) == 0) {
		r->kind = RPISOC_ADC_VOLT;
		unit = 'V';
		p += 5;
	} else
		return (false);
	if (!rpisocIsDigit(*p))
		return (false);
	while (p < end && rpisocIsDigit(*p))
		p++;
	if (end - p < 2 || p[0] != ')' || p[1] != '=')
		return (false);
	p = rpisocAdcNumber(p + 2, &r->milli);
	if (p == NULL || p >= end || *p != unit)
		return (false);
	for (p++; p < end && (*p == ' ' || *p == '\r'); p++)
		;
	return (p == end);
}

/* The end of the line at p: its newline, or the NUL. */
static const char *
rpisocLineEnd(const char *p)
{

	while (*p != '\0' && *p != '\n')
		p++;
	return (p);
}

int
rpisocAdcParse(const char *text, struct rpisocAdcRail *rails, size_t max,
    size_t *n)
{
	struct rpisocAdcRail r;
	const char *end;
	size_t count = 0, i;

	for (; *text != '\0'; text = *end == '\n' ? end + 1 : end) {
		end = rpisocLineEnd(text);
		if (!rpisocAdcLine(text, end, &r) || count >= max)
			continue;
		for (i = 0; i < count; i++)
			if (strcmp(rails[i].name, r.name) == 0)
				break;
		if (i == count)
			rails[count++] = r;
	}
	*n = count;
	return (count == 0 ? EINVAL : 0);
}

int
rpisocAdcFind(const char *text, const char *name, enum rpisocAdcKind *kind,
    int32_t *milli)
{
	struct rpisocAdcRail r;
	const char *end;

	if (*name == '\0')
		return (EINVAL);
	for (; *text != '\0'; text = *end == '\n' ? end + 1 : end) {
		end = rpisocLineEnd(text);
		if (rpisocAdcLine(text, end, &r) && strcmp(r.name, name) == 0) {
			*kind = r.kind;
			*milli = r.milli;
			return (0);
		}
	}
	return (ENOENT);
}

size_t
rpisocAdcBase(const char *name, char *out, size_t outLen)
{
	size_t len = strlen(name);

	if (len > 2 && name[len - 2] == '_' &&
	    (name[len - 1] == 'A' || name[len - 1] == 'V'))
		len -= 2;
	if (len + 1 > outLen)
		return (0);
	memcpy(out, name, len);
	out[len] = '\0';
	return (len);
}
