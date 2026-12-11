/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 */

/* Parse and least-squares fit for tools/wdograte; see wdograte_fit.h. */

#include <errno.h>
#include <math.h>
#include <stdlib.h>

#include "wdograte_fit.h"

/* Read one decimal number; advance *p past it and any following blanks. */
static int
readNumber(const char **p, uint64_t *value)
{
	char *end;

	while (**p == ' ' || **p == '\t')
		(*p)++;
	if (**p < '0' || **p > '9')
		return (EINVAL);
	errno = 0;
	*value = strtoull(*p, &end, 10);
	if (errno != 0)
		return (EINVAL);
	*p = end;
	return (0);
}

int
wdogRateParse(const char *text, struct wdogRateSample *out)
{
	const char *p = text;
	uint64_t ticks, ns;

	if (readNumber(&p, &ticks) != 0 || ticks > UINT32_MAX ||
	    readNumber(&p, &ns) != 0)
		return (EINVAL);
	while (*p == ' ' || *p == '\t' || *p == '\n')
		p++;
	if (*p != '\0')
		return (EINVAL);
	out->ticks = (uint32_t)ticks;
	out->ns = ns;
	return (0);
}

/* Classify the series; WDOGRATE_OK means a plain falling counter. */
static enum wdogRateStatus
classify(const struct wdogRateSample *s, size_t n)
{
	size_t i;
	int equal = 1, rise = 0;

	if (n < 2)
		return (WDOGRATE_FEW);
	for (i = 1; i < n; i++)
		if (s[i].ns < s[i - 1].ns)
			return (WDOGRATE_NOTIME);
	if (s[n - 1].ns == s[0].ns)
		return (WDOGRATE_NOTIME);
	for (i = 1; i < n; i++) {
		if (s[i].ticks != s[0].ticks)
			equal = 0;
		if (s[i].ticks > s[i - 1].ticks)
			rise = 1;
	}
	if (equal)
		return (WDOGRATE_FROZEN);
	return (rise ? WDOGRATE_REARM : WDOGRATE_OK);
}

void
wdogRateFit(const struct wdogRateSample *s, size_t n,
    struct wdogRateResult *out)
{
	double x, y, mx = 0, my = 0, sxx = 0, sxy = 0, slope, sum = 0, d;
	size_t i;

	out->rate = out->ratio = out->residual = 0;
	out->status = classify(s, n);
	if (out->status != WDOGRATE_OK)
		return;
	/* Seconds from the first sample keep the doubles small. */
	for (i = 0; i < n; i++) {
		mx += (double)(s[i].ns - s[0].ns) / 1e9;
		my += s[i].ticks;
	}
	mx /= (double)n;
	my /= (double)n;
	for (i = 0; i < n; i++) {
		x = (double)(s[i].ns - s[0].ns) / 1e9 - mx;
		y = s[i].ticks - my;
		sxx += x * x;
		sxy += x * y;
	}
	slope = sxy / sxx;
	for (i = 0; i < n; i++) {
		x = (double)(s[i].ns - s[0].ns) / 1e9 - mx;
		d = (s[i].ticks - my) - slope * x;
		sum += d * d;
	}
	out->rate = -slope;
	out->ratio = out->rate / WDOGRATE_EXPECTED;
	out->residual = sqrt(sum / (double)n);
}

const char *
wdogRateStatusName(enum wdogRateStatus status)
{

	switch (status) {
	case WDOGRATE_OK:
		return ("counting down");
	case WDOGRATE_FEW:
		return ("too few samples");
	case WDOGRATE_NOTIME:
		return ("time did not advance");
	case WDOGRATE_FROZEN:
		return ("frozen: the timer is not running");
	case WDOGRATE_REARM:
		return ("rising: wrap or re-arm during the run");
	}
	return ("unknown");
}
