/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Epoch arithmetic for tools/efitime; see efitime_calc.h. */

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>

#include "efitime_calc.h"

static int
isLeap(unsigned year)
{

	return ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0);
}

static unsigned
daysInMonth(unsigned year, unsigned mon)
{
	static const unsigned days[] =
	    { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

	return (mon == 2 && isLeap(year) ? 29 : days[mon - 1]);
}

int
efiTimeEpoch(const struct efiTime *t, int64_t *epoch)
{
	int64_t days;
	unsigned y, m;

	if (t->year < 1970 || t->year > 2099 || t->mon < 1 || t->mon > 12 ||
	    t->mday < 1 || t->mday > daysInMonth(t->year, t->mon) ||
	    t->hour > 23 || t->min > 59 || t->sec > 59 ||
	    t->nsec >= 1000000000u ||
	    (t->tz != EFITIME_TZ_UNSPECIFIED && (t->tz < -1440 || t->tz > 1440)))
		return (EINVAL);
	days = 0;
	for (y = 1970; y < t->year; y++)
		days += isLeap(y) ? 366 : 365;
	for (m = 1; m < t->mon; m++)
		days += daysInMonth(t->year, m);
	days += t->mday - 1;
	*epoch = days * 86400 + t->hour * 3600 + t->min * 60 + t->sec;
	return (0);
}

size_t
efiTimeLine(int64_t epoch, int tz, int dst, int64_t before, int64_t after,
    char *out, size_t len)
{
	int64_t mean = before + (after - before) / 2;

	return ((size_t)snprintf(out, len, "efitime epoch=%" PRId64
	    " tz=%d dst=%d system=%" PRId64 " diffS=%" PRId64, epoch, tz, dst,
	    mean, epoch - mean));
}
